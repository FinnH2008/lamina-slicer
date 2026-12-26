#include "core/Rig.h"
#include "core/Advisor.h"
#include "core/Analysis.h"
#include "core/Brain.h"
#include "core/Engine.h"
#include "core/Paint.h"
#include "core/Monitor.h"
#include "core/Project.h"
#include "core/Settings.h"
#include "core/Shape.h"
#include "core/Updater.h"
#include "core/Uploader.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QFile>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QtEndian>
#include <private/qzipwriter_p.h>

// Kleiner HTTP-Server, der sich merkt, was ein Drucker bekommen haette.
class FakePrinter : public QTcpServer
{
public:
    QByteArray request, answer = "{}";
    QByteArrayList seen;
    QByteArray user, password;
    FakePrinter()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            auto *s = nextPendingConnection();
            auto *buf = new QByteArray;
            connect(s, &QObject::destroyed, this, [buf] { delete buf; });
            connect(s, &QTcpSocket::readyRead, this, [this, s, buf] {
                *buf += s->readAll();
                const auto head = buf->indexOf("\r\n\r\n");
                if (head < 0)
                    return;
                static const QRegularExpression len("content-length: (\\d+)", QRegularExpression::CaseInsensitiveOption);
                const auto m = len.match(QString::fromLatin1(buf->left(head)));
                if (buf->size() < head + 4 + m.captured(1).toLongLong())
                    return;
                request = *buf;
                seen << request.left(request.indexOf(" HTTP/"));
                buf->clear();
                const bool ok = user.isEmpty() || authorized();
                s->write(ok ? "HTTP/1.1 201 Created\r\nContent-Length: " + QByteArray::number(answer.size()) + "\r\n\r\n" + answer
                            : QByteArray("HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: Digest realm=\"Printer API\", "
                              "nonce=\"abc\"\r\nContent-Length: 0\r\n\r\n"));
            });
        });
    }
    QString host() const { return QStringLiteral("127.0.0.1:%1").arg(serverPort()); }

private:
    bool authorized() const
    {
        const auto get = [this](const char *k) {
            const QRegularExpression e(QStringLiteral("[ ,]%1=\"?([^\",\r]+)").arg(k));
            return e.match(QString::fromLatin1(request.left(4000))).captured(1).toLatin1();
        };
        const auto md5 = [](const QByteArray &b) { return QCryptographicHash::hash(b, QCryptographicHash::Md5).toHex(); };
        const auto verb = request.left(request.indexOf(' '));
        const auto ha1 = md5(user + ":Printer API:" + password), ha2 = md5(verb + ":" + get("uri"));
        const auto want = get("qop").isEmpty() ? md5(ha1 + ":abc:" + ha2)
                                               : md5(ha1 + ":abc:" + get("nc") + ":" + get("cnonce") + ":" + get("qop") + ":" + ha2);
        return get("username") == user && get("response") == want;
    }
};

class Tests : public QObject
{
    Q_OBJECT
    Library lib;

    struct Result { QByteArray gcode; QStringList warnings; QString error; };
    Result slice(const SliceJob &job)
    {
        Engine e;
        Result r;
        bool over = false;
        connect(&e, &Engine::finished, this, [&](const QByteArray &g, const QStringList &w) { r.gcode = g; r.warnings = w; over = true; });
        connect(&e, &Engine::failed, this, [&](const QString &m, const QString &d) { r.error = m + "\n" + d; over = true; });
        e.start(job);
        if (!QTest::qWaitFor([&] { return over; }, 90000))
            r.error = "Zeit abgelaufen";
        return r;
    }
    static RecipeState state(const QJsonObject &r)
    {
        const auto m = r["mix"].toArray();
        RecipeState s{m[0].toDouble(), m[1].toDouble(), m[2].toDouble(), r["layer"].toDouble(), r["fixed"].toObject(), {}};
        return s;
    }
    static QMatrix4x4 at(double x, double y) { QMatrix4x4 m; m.translate(float(x), float(y), 0); return m; }

private slots:
    void initTestCase()
    {
        QString error;
        QVERIFY2(lib.load(QStringLiteral(LAMINA_SOURCE "/profiles"), &error), qPrintable(error));
    }

    void libraryIsSane()
    {
        QCOMPARE(lib.printers().size(), 2);
        for (const auto &p : lib.printers()) {
            int bambu = 0;
            for (const auto &x : p.materials) {
                const auto m = x.toObject(), v = m["values"].toObject();
                const auto who = qPrintable(p.id + " " + m["id"].toString());
                bambu += m["brand"] == "Bambu Lab";
                QVERIFY2(!p.bases[m["class"].toString()].toObject().isEmpty(), who);
                QVERIFY2(v["nozzle"].toDouble() >= 170, who);
                if (m["level"] != "no") {
                    QVERIFY2(v["nozzle"].toDouble() <= p.info["maxNozzle"].toDouble(), who);
                    QVERIFY2(v["nozzleFirst"].toDouble() <= p.info["maxNozzle"].toDouble(), who);
                    QVERIFY2(v["bed"].toDouble() <= p.info["maxBed"].toDouble(), who);
                }
                QVERIFY2(v["maxFlow"].toDouble() > 0 && v["maxFlow"].toDouble() <= 35, who);
                QVERIFY2(v["ratio"].toDouble() > .4 && v["ratio"].toDouble() <= 1.15, who);
                QVERIFY2(v["fanMin"].toDouble() <= v["fanMax"].toDouble(), who);
                QVERIFY2(!m["source"].toString().isEmpty() && !m["origin"].toString().isEmpty(), who);
            }
            QVERIFY(bambu >= 40);
        }
    }

    void recipesBlend()
    {
        const auto &p = *lib.printer("kobra-s1");
        RecipeState s;
        s.speed = 1; s.beauty = s.strength = 0;
        const auto fast = Recipe::blend(p, s);
        s.speed = 0; s.beauty = 1;
        const auto nice = Recipe::blend(p, s);
        QVERIFY(fast["outer_wall_speed"].toDouble() > nice["outer_wall_speed"].toDouble());
        s.manual["wall_loops"] = "7";
        QCOMPARE(Recipe::blend(p, s)["wall_loops"], QString("7"));
    }

    void flushVolumes()
    {
        const QColor white("#ffffff"), black("#000000");
        QCOMPARE(Recipe::flushVolume(white, white), 0);
        QVERIFY(Recipe::flushVolume(black, white) > 2 * Recipe::flushVolume(white, black));
        const auto &p = *lib.printer("kobra-s1");
        const auto m = p.materials[0].toObject()["id"].toString();
        const auto a = Recipe::process(p, {}, {{m, black, {}}, {m, white, {}}})["flush_volumes_matrix"].toArray();
        QCOMPARE(a.size(), 4);
        QCOMPARE(a[0].toString(), QString("0"));
        QCOMPARE(a[1].toString().toInt(), Recipe::flushVolume(black, white));
        QCOMPARE(a[2].toString().toInt(), Recipe::flushVolume(white, black));
    }

    void meshRoundTrip()
    {
        QTemporaryDir d;
        QString error;
        const auto box = Mesh::box("a", 10, 20, 30);
        QCOMPARE(qRound(box.volume()), 6000);
        QVERIFY(box.writeStl(d.filePath("a.stl"), {}, &error));
        const auto back = Mesh::load(d.filePath("a.stl"), &error);
        QCOMPARE(back.size(), 1);
        QCOMPARE(back[0].triangles(), 12);
        QCOMPARE(qRound(back[0].volume()), 6000);

        QFile f(d.filePath("b.obj"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1/1/1 2/2/2 3 4\nf -4 -3 -2\n");
        f.close();
        const auto obj = Mesh::load(f.fileName(), &error);
        QCOMPARE(obj.size(), 1);
        QCOMPARE(obj[0].triangles(), 3);
    }

    void shapesAreClosed()
    {
        QFontDatabase::addApplicationFont(QStringLiteral(LAMINA_SOURCE "/assets/BricolageGrotesque.ttf"));
        const QVector<Mesh> all{Shape::cylinder(20, 10), Shape::cone(20, 10), Shape::ball(20), Shape::ring(20, 12, 5), Shape::hook(40),
                                Shape::sign("Öffi & B8%", 12, 2, 1.2f, true), Shape::sign("Lamina", 12, 2, 1.2f, false),
                                Shape::sign("ABCDEFGHIJKLMNOPQRSTUVW", 9, 2, 1, true), Shape::sign("XYZÄÖÜß0123456789 äöü€@#", 20, 2, 1, true),
                                Shape::sign("abcdefghijklmnopqrstuvwx", 14, 2, 1, true), Shape::sign("yz!?\"§$%&/()=+*~<>|;:_", 7, 2, 1, false)};
        for (const auto &m : all) {
            const auto a = Analysis::of(m, {});
            QVERIFY2(m.triangles() > 50 && a.volume > 100, qPrintable(m.name));
            QVERIFY2(a.openEdges == 0, qPrintable(m.name + QString::number(a.openEdges)));
        }
        QVERIFY(Analysis::of(all[5], {}).overhang < 1 && Analysis::of(all[6], {}).overhang < 1);
        QVERIFY(qAbs(Analysis::of(all[0], {}).volume - M_PI * 1000) < 20);
        // Ein H besteht in der Schrift aus drei Teilen, das darf keine Kerben geben.
        const auto h = Analysis::of(Shape::sign("H", 14.5f, 2, 1, false), {}).volume, none = Analysis::of(Shape::sign("I", 14.5f, 2, 1, false), {}).volume;
        QVERIFY(h > none * 1.5);
        QVERIFY(qAbs(Analysis::of(all[3], {}).volume - M_PI * (100 - 36) * 5) < 15);
    }

    void cutsAreClosed()
    {
        QString error;
        const auto tower = Mesh::load(QStringLiteral(LAMINA_SOURCE "/assets/samples/lamina-turm.stl"), &error)[0];
        QMatrix4x4 tilt;
        tilt.rotate(37, 1, .4f, 0);
        const QVector<QPair<Mesh, QMatrix4x4>> all{{Mesh::box("b", 10, 20, 30), {}}, {Shape::ring(40, 20, 30), {}}, {Shape::ring(40, 20, 30), tilt}, {tower, {}}, {tower, tilt}};
        for (const auto &[m, t] : all) {
            QVector3D lo, hi;
            m.bounds(&lo, &hi, t);
            const auto h = Shape::cut(m, t, lo.z() + (hi.z() - lo.z()) * .4f);
            const auto a = Analysis::of(h.lower, {}), b = Analysis::of(h.upper, {}), whole = Analysis::of(m, t);
            QVERIFY(a.volume > 0 && b.volume > 0);
            QVERIFY2(qAbs(a.volume + b.volume - whole.volume) < whole.volume * .002, qPrintable(m.name));
            QVERIFY2(a.openEdges <= whole.openEdges + 4 && b.openEdges <= whole.openEdges + 4,
                     qPrintable(QStringLiteral("%1: %2 %3 statt %4").arg(m.name).arg(a.openEdges).arg(b.openEdges).arg(whole.openEdges)));
        }
        const auto flipped = Shape::mirrored(tower, 0);
        QVERIFY(qAbs(flipped.volume() - tower.volume()) < 1);
    }

    void posesAvoidOverhang()
    {
        // Tisch auf dem Kopf: Platte unten braucht keine Stuetzen.
        Mesh table = Mesh::box("t", 40, 40, 4);
        for (auto &p : table.v)
            p.setZ(p.z() + 30);
        for (const auto &[x, y] : {std::pair(0, 0), {35, 0}, {0, 35}, {35, 35}}) {
            auto leg = Mesh::box("l", 5, 5, 30);
            for (auto &p : leg.v)
                p += QVector3D(float(x), float(y), 0);
            table.v += leg.v;
        }
        QVERIFY(Analysis::of(table, {}).overhang > 1000);
        QMatrix4x4 m;
        m.rotate(Analysis::bestPose(table));
        // Uebrig bleiben nur die verdeckten Stirnseiten der vier Beine.
        QVERIFY(Analysis::of(table, m).overhang <= 101);
    }

    void projectsRoundTrip()
    {
        QTemporaryDir d;
        QString error;
        Project p{{{"format", 1}, {"meshes", 2}, {"x", "ü"}}, {Mesh::box("a", 1, 2, 3), Shape::ball(9)}}, q;
        QVERIFY(p.save(d.filePath("a.lamina"), &error));
        QVERIFY2(Project::load(d.filePath("a.lamina"), &q, &error), qPrintable(error));
        QCOMPARE(q.state["x"].toString(), QString("ü"));
        QCOMPARE(q.meshes.size(), 2);
        QCOMPARE(q.meshes[1].triangles(), p.meshes[1].triangles());
        QFile bad(d.filePath("b.lamina"));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("kein zip");
        bad.close();
        QVERIFY(!Project::load(bad.fileName(), &q, &error) && !error.isEmpty());
    }

    void printerStatus()
    {
        const auto k = Monitor::parse("moonraker", R"({"result":{"status":{"print_stats":{"state":"printing","filename":"a.gcode","print_duration":600},"virtual_sdcard":{"progress":0.25},"extruder":{"temperature":219.6,"target":220},"heater_bed":{"temperature":55,"target":55}}}})");
        QCOMPARE(k["state"].toString(), QString("printing"));
        QCOMPARE(k["remaining"].toInt(), 1800);
        const auto p = Monitor::parse("prusalink", R"({"job":{"id":42,"progress":80,"time_remaining":120},"printer":{"state":"PAUSED","temp_nozzle":200,"target_nozzle":215,"temp_bed":60,"target_bed":60}})");
        QCOMPARE(p["state"].toString(), QString("paused"));
        QCOMPARE(p["job"].toString(), QString("42"));
        QCOMPARE(p["progress"].toDouble(), .8);
        QVERIFY(Monitor::parse("prusalink", "<html>").isEmpty());

        FakePrinter prusa;
        prusa.answer = R"({"job":{"id":7,"progress":10},"printer":{"state":"PRINTING"}})";
        Monitor m;
        QSignalSpy up(&m, &Monitor::updated);
        m.start("prusalink", prusa.host(), {});
        QVERIFY(up.wait(4000));
        m.command("pause");
        QVERIFY(QTest::qWaitFor([&] { return prusa.seen.contains("PUT /api/v1/job/7/pause"); }, 3000));
        m.command("stop");
        QVERIFY(QTest::qWaitFor([&] { return prusa.seen.contains("DELETE /api/v1/job/7"); }, 3000));
    }

    void brokenFilesAreRejected()
    {
        QTemporaryDir d;
        for (const auto &name : {"x.stl", "x.obj", "x.3mf", "x.txt"}) {
            QFile f(d.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("solid kaputt\nf 9 9 9\n" + QByteArray(200, '\xff'));
            f.close();
            QString error;
            QVERIFY(Mesh::load(f.fileName(), &error).isEmpty());
            QVERIFY(!error.isEmpty());
        }
    }

    void postProcessFixes()
    {
        const auto s1 = PostProcess::run("SET_PRESSURE_ADVANCE ADVANCE=0.035; Override pressure advance value\n", "kobra-s1", {}, {}, {});
        QVERIFY(s1.contains("ADVANCE=0.035 ;"));
        const auto mini = PostProcess::run("M900 K0.27 ; pa\nG1 X1\n", "prusa-mini", {}, {}, {});
        QVERIFY(mini.contains("M572 S0.27"));
        QVERIFY(!mini.contains("M900"));
    }

    void towersChangeWithHeight()
    {
        QByteArray in;
        for (int i = 1; i <= 100; ++i)
            in += ";LAYER_CHANGE\n;Z:" + QByteArray::number(i * .2) + "\n;HEIGHT:0.2\nG1 Z" + QByteArray::number(i * .2) + "\nG1 X1 E1\n";
        const auto t = PostProcess::run(in, "kobra-s1", {"temp", 220, -5, 8}, {}, {});
        for (const char *s : {"S215", "S210"})
            QVERIFY2(t.contains(s), s);
        QVERIFY(t.indexOf("S215") > t.indexOf(";Z:8") && t.indexOf("S215") < t.indexOf(";Z:8.6"));
        const auto pa = PostProcess::run(in, "prusa-mini", {"pa", .1, .02, 5}, {}, {});
        QVERIFY(pa.contains("M572 S0.12") && pa.contains("M572 S0.14") && pa.contains("M572 S0.16"));
    }

    void wishesAreUnderstood()
    {
        const Facts f;
        const auto shelf = Advisor::guess("Regal_Halter-v2", QStringLiteral("soll draußen 5 kg tragen"), f);
        QCOMPARE(shelf.kind, QString("holder"));
        QCOMPARE(shelf.load, 2);
        QVERIFY(shelf.hot);
        QVERIFY(!shelf.bendy);
        const auto not_ = Advisor::guess("teil", QStringLiteral("muss nichts tragen, soll schön werden"), f);
        QCOMPARE(not_.load, 0);
        QCOMPARE(not_.priority, QString("beauty"));
        QCOMPARE(Advisor::guess("x", QStringLiteral("druckt nachts"), f).priority, QString("quiet"));

        const auto reply = [](const QByteArray &inner) {
            return QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{{"message", QJsonObject{{"content", QString::fromUtf8(inner)}}}}}}}).toJson();
        };
        const QByteArray good = R"({"seen":"x","name":"Regalhalter","kind":"holder","load":"heavy","fine":false,"fit":false,"hot":true,"bendy":false,"priority":"strength"})";
        const auto a = Advisor::answer(reply(good), "draußen");
        QVERIFY(a && a->ai && a->hot && a->load == 2);
        QCOMPARE(a->priority, QString("strength"));
        const auto b = Advisor::answer(reply(good), "  "); // ohne Wunsch wird nichts hineingelesen
        QVERIFY(b && !b->hot);
        QCOMPARE(b->priority, QString("balanced"));
        for (const auto &bad : {QByteArray(), QByteArray("<html>"), reply("kein json"), reply(R"({"kind":"rakete"})")})
            QVERIFY(!Advisor::answer(bad, {}));
    }

    // Jede Deutung ergibt fuer jeden Drucker gueltige Werte.
    void adviceIsAlwaysValid()
    {
        for (const auto &p : lib.printers()) {
            const Slot pla{p.id == "prusa-mini" ? "prusament-pla" : "anycubic-pla", QColor("#000000"), {}};
            for (const auto &k : Advisor::kinds())
                for (int load = 0; load < 3; ++load)
                    for (int bits = 0; bits < 16; ++bits)
                        for (const char *wish : {"balanced", "speed", "beauty", "strength", "quiet"})
                            for (const double tall : {.8, 30., 170.}) {
                                Insight in;
                                in.kind = k.id; in.load = load; in.priority = wish;
                                in.fine = bits & 1; in.fit = bits & 2; in.hot = bits & 4; in.bendy = bits & 8;
                                Facts f;
                                f.size = QVector3D(175, 20, float(tall));
                                f.shape.contact = 40; f.shape.overhang = tall * 10; f.shape.height = tall;
                                f.thin = .8; f.poseOverhang = 5;
                                const auto a = Advisor::advise(in, f, p, pla);
                                QVERIFY2(!p.recipe(a.recipe).isEmpty(), qPrintable(a.recipe));
                                bool offered = false;
                                for (const auto &l : p.info["layers"].toArray())
                                    offered |= qAbs(l.toDouble() - a.layer) < .001;
                                QVERIFY(offered && !a.reasons.isEmpty());
                                for (auto it = a.params.begin(); it != a.params.end(); ++it) {
                                    const auto *s = setting(it.key());
                                    QVERIFY2(s, qPrintable(it.key()));
                                    if (*s->options)
                                        QVERIFY(('|' + QString::fromUtf8(s->options)).contains('|' + it.value() + '='));
                                }
                                if (in.hot || in.bendy)
                                    QVERIFY2(!a.materialId.isEmpty() && p.material(a.materialId)["level"] != "no", qPrintable(p.id));
                                if (load == 2)
                                    QCOMPARE(a.params["wall_loops"], QString("6"));
                            }
        }
    }

    void wallsAreMeasured()
    {
        // Rohr mit 2 mm Wand, ueber die ganze Hoehe.
        QPainterPath p;
        p.setFillRule(Qt::OddEvenFill);
        p.addEllipse(QPointF(0, 0), 20, 20);
        p.addEllipse(QPointF(0, 0), 18, 18);
        const double t = Analysis::thinnest(Shape::extrude(p, 0, 40), {});
        QVERIFY2(qAbs(t - 2) < .15, qPrintable(QString::number(t)));
        QVERIFY(Analysis::thinnest(Mesh::box("b", 20, 20, 20), {}) > 19);
    }

    // Vorschlaege laufen durch die echte Engine, auch mit Stuetzen und Rand.
    void adviceSlices()
    {
        if (Engine::find().isEmpty())
            QSKIP("Keine Engine");
        const Mesh hook = Shape::hook(40);
        for (const auto &p : lib.printers())
            for (const auto &[kind, load] : {std::pair("holder", 2), {"figure", 0}, {"mechanical", 1}}) {
                const Slot slot{p.id == "prusa-mini" ? "prusament-petg" : "anycubic-asa", QColor("#000000"), {}};
                Insight in;
                in.kind = kind; in.load = load; in.fine = load == 0;
                Facts f;
                f.size = QVector3D(80, 20, 60);
                f.shape.contact = 50; f.shape.overhang = 300;
                const auto a = Advisor::advise(in, f, p, slot);
                QVERIFY(a.supports && a.brim);
                const auto r = p.recipe(a.recipe);
                RecipeState s;
                s.speed = r["mix"][0].toDouble(); s.beauty = r["mix"][1].toDouble(); s.strength = r["mix"][2].toDouble();
                s.fixed = r["fixed"].toObject();
                s.layer = a.layer; s.supports = a.supports; s.brim = a.brim; s.manual = a.params;
                const auto out = slice({&p, s, {slot}, {{&hook, at(80, 80), 0, {}, {}}}, {}, {}, {}});
                QVERIFY2(out.error.isEmpty() && !out.gcode.isEmpty(), qPrintable(p.id + " " + kind + " " + out.error));
            }
    }

    // Laden mit Abbruch, beschaedigte Datei, Pruefsumme und Loeschen.
    void aiDownload()
    {
        QByteArray model(3'000'000, 'M'), eyes(500'000, 'E');
        bool cut = true, spoil = false;
        QByteArrayList ranges;
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto *s = server.nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, s, [&, s] {
                const auto q = s->readAll();
                auto body = q.startsWith("GET /model") ? model : eyes;
                static const QRegularExpression re("range: bytes=(\\d+)-", QRegularExpression::CaseInsensitiveOption);
                const auto m = re.match(QString::fromLatin1(q));
                const qsizetype from = m.captured(1).toLongLong();
                if (m.hasMatch())
                    ranges << q.left(10) + m.captured(1).toLatin1();
                if (spoil)
                    body[body.size() - 1] = 'x';
                body = body.mid(from);
                s->write((from ? "HTTP/1.1 206 Partial Content" : "HTTP/1.1 200 OK") + QByteArray("\r\nConnection: close\r\nContent-Length: ") + QByteArray::number(body.size()) + "\r\n\r\n");
                s->write(cut ? body.left(body.size() / 2) : body);
                s->disconnectFromHost();
            });
        });
        QTemporaryDir d;
        QFile program(d.filePath("llama"));
        QVERIFY(program.open(QIODevice::WriteOnly));
        program.close();
        qputenv("LAMINA_LLAMA", program.fileName().toUtf8());
        const auto part = [&](const char *name, const QByteArray &data) {
            return QJsonObject{{"file", QString(name) + ".gguf"}, {"url", QStringLiteral("http://127.0.0.1:%1/%2").arg(server.serverPort()).arg(name)},
                               {"size", data.size()}, {"sha256", QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex())}};
        };
        const QJsonObject manifest{{"model", part("model", model)}, {"eyes", part("eyes", eyes)}};
        const QString folder = d.filePath("ki");
        Brain b(folder, manifest);
        QSignalSpy ok(&b, &Brain::installed), bad(&b, &Brain::installFailed);
        b.install();
        QVERIFY(bad.wait(5000)); // Verbindung reisst mittendrin ab
        QCOMPARE(b.state(), Brain::Missing);
        QVERIFY2(b.progress() > .2 && b.progress() < 1, qPrintable(QString::number(b.progress()) + " " + bad[0][0].toString()));
        cut = false;
        b.install();
        QVERIFY(ok.wait(5000));
        QCOMPARE(b.state(), Brain::Ready);
        QVERIFY(!ranges.isEmpty() && ranges.first().startsWith("GET /model")); // hat fortgesetzt
        QCOMPARE(Brain(folder, manifest).state(), Brain::Ready);
        b.remove();
        QCOMPARE(b.state(), Brain::Missing);
        QVERIFY(QDir(folder).entryList(QDir::Files).isEmpty());
        spoil = true;
        bad.clear();
        b.install();
        QVERIFY(bad.wait(5000)); // falsche Pruefsumme: nichts bleibt liegen
        QCOMPARE(b.state(), Brain::Missing);
        QVERIFY(!QFile::exists(folder + "/model.gguf") && !QFile::exists(folder + "/model.gguf.part"));

        // Startet das Programm nicht, kommt trotzdem eine Antwort, damit die Regeln uebernehmen.
        spoil = false;
        b.install();
        QVERIFY(ok.wait(5000));
        QSignalSpy said(&b, &Brain::answered);
        b.ask("{}");
        QVERIFY(said.wait(8000));
        QVERIFY(said.first().first().toByteArray().isEmpty());
        qunsetenv("LAMINA_LLAMA");
    }

    void updates()
    {
        QCoreApplication::setApplicationVersion("0.1.0");
        const QByteArray setup(200000, 'S');
        const auto sha = QCryptographicHash::hash(setup, QCryptographicHash::Sha256).toHex();
        QByteArray answer;
        // Liefert die Release-Auskunft und die Datei.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto *s = server.nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, s, [&, s] {
                const auto body = s->readAll().startsWith("GET /setup") ? setup : answer;
                s->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                s->disconnectFromHost();
            });
        });
        const QByteArray base = "http://127.0.0.1:" + QByteArray::number(server.serverPort());
        const auto json = [&](const QByteArray &tag, const QByteArray &digest) {
            return "{\"tag_name\":\"" + tag + "\",\"assets\":[{\"name\":\"Lamina-Setup.exe\",\"digest\":\"" + digest
                + "\",\"browser_download_url\":\"" + base + "/setup\"}]}";
        };
        QVERIFY(Updater::parse(json("v0.1.0", "sha256:" + sha), "0.1.0").version.isEmpty());
        QVERIFY(Updater::parse(json("v0.0.9", "sha256:" + sha), "0.1.0").version.isEmpty());
        QVERIFY(Updater::parse(json("v0.2.0", ""), "0.1.0").version.isEmpty()); // ohne Pruefsumme nie
        QCOMPARE(Updater::parse(json("v0.10.0", "sha256:" + sha), "0.9.0").version, QString("0.10.0"));

        QTemporaryDir d;
        Updater good(d.filePath("a"));
        QSignalSpy ready(&good, &Updater::ready);
        answer = json("v0.2.0", "sha256:" + sha);
        good.check(QUrl(base + "/latest"));
        QVERIFY(ready.wait(5000));
        QCOMPARE(good.readyVersion(), QString("0.2.0"));

        Updater bad(d.filePath("b"));
        QSignalSpy idle(&bad, &Updater::idle);
        answer = json("v0.2.0", "sha256:" + QByteArray(64, 'a'));
        bad.check(QUrl(base + "/latest"));
        QVERIFY(idle.wait(5000));
        QVERIFY(bad.readyVersion().isEmpty() && !bad.install(false));
        QVERIFY(!QFile::exists(d.filePath("b/Lamina-Setup.exe")));
    }

    void uploads()
    {
        const QByteArray gcode(300000, 'G');
        FakePrinter klipper;
        Uploader u;
        QSignalSpy done(&u, &Uploader::done);
        u.send("moonraker", klipper.host(), {}, "teil.gcode", gcode, true);
        QVERIFY(done.wait(5000));
        QVERIFY(done.takeFirst()[0].toBool());
        QVERIFY(klipper.request.startsWith("POST /server/files/upload"));
        QVERIFY(klipper.request.contains("filename=\"teil.gcode\"") && klipper.request.contains(gcode));

        FakePrinter prusa;
        prusa.user = "maker"; prusa.password = "geheim";
        u.send("prusalink", prusa.host(), "geheim", "teil.gcode", gcode, true);
        QVERIFY(done.wait(5000));
        const auto r = done.takeFirst();
        QVERIFY2(r[0].toBool(), qPrintable(r[1].toString()));
        QVERIFY(prusa.request.startsWith("PUT /api/v1/files/usb/teil.gcode"));
        QVERIFY(prusa.request.toLower().contains("print-after-upload: ?1"));

        Uploader wrong;
        QSignalSpy no(&wrong, &Uploader::done);
        wrong.send("prusalink", prusa.host(), "falsch", "teil.gcode", gcode, true);
        QVERIFY(no.wait(5000));
        QVERIFY(!no[0][0].toBool());
        QVERIFY(Uploader::baseUrl("moonraker", "file:///etc").isEmpty());
        QCOMPARE(Uploader::baseUrl("moonraker", "192.168.1.4").port(), 7125);
    }

    void twoColours()
    {
        if (Engine::find().isEmpty())
            QSKIP("Keine Engine");
        const auto &p = *lib.printer("kobra-s1");
        const auto m = p.materials[0].toObject()["id"].toString();
        const Mesh a = Mesh::box("a", 20, 20, 4), b = Mesh::box("b", 20, 20, 4);
        QByteArray out[2];
        for (int i = 0; i < 2; ++i) {
            RecipeState s;
            s.flushMultiplier = i ? 1.6 : .6;
            SliceJob j{&p, s, {{m, QColor("#000000"), {}}, {m, QColor("#ffffff"), {}}}, {{&a, at(60, 60), 0, {}, {}}, {&b, at(100, 60), 1, {}, {}}}, {}, {}, {}};
            const auto r = slice(j);
            QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
            out[i] = r.gcode;
            QVERIFY(SliceStats::parse(r.gcode).changes > 0);
        }
        // Unsere Matrix muss in der fertigen Datei stehen, mal Multiplikator und hoechstens 900.
        static const QRegularExpression matrix("flush_volumes_matrix = 0,(\\d+),(\\d+),0");
        for (int i = 0; i < 2; ++i) {
            const double f = i ? 1.6 : .6;
            const auto m2 = matrix.match(QString::fromLatin1(out[i]));
            QVERIFY(m2.hasMatch());
            QVERIFY(qAbs(m2.captured(1).toDouble() - qMin(900., f * Recipe::flushVolume("#000000", "#ffffff"))) < 2);
            QVERIFY(qAbs(m2.captured(2).toDouble() - qMin(900., f * Recipe::flushVolume("#ffffff", "#000000"))) < 2);
        }
        QVERIFY(out[0].contains("flush_multiplier = 0.6"));
        QVERIFY(out[1].contains("flush_multiplier = 1.6"));
    }

    // Eigene Werte je Teil, Farbwechsel nach Hoehe und Pausen.
    void zonesReachTheFile()
    {
        if (Engine::find().isEmpty())
            QSKIP("Keine Engine");
        const auto &p = *lib.printer("kobra-s1");
        const auto m = p.materials[0].toObject()["id"].toString();
        const Mesh box = Mesh::box("a", 30, 30, 6);
        const auto grams = [&](const SliceObject &o, QByteArray *g = nullptr) {
            const auto r = slice({&p, {}, {{m, QColor("#000000"), {}}, {m, QColor("#ffffff"), {}}}, {o}, {}, {}, {}});
            if (!r.error.isEmpty())
                qWarning().noquote() << r.error;
            if (g)
                *g = r.gcode;
            return r.error.isEmpty() ? SliceStats::parse(r.gcode).grams : -1;
        };
        const double plain = grams({&box, at(60, 60), 0, {}, {}});
        QVERIFY(plain > 0);
        QVERIFY(grams({&box, at(60, 60), 0, {{"sparse_infill_density", "90%"}}, {}}) > plain * 1.2);
        QVERIFY(grams({&box, at(60, 60), 0, {}, {{2, 4, -1, {{"sparse_infill_density", "100%"}}}}}) > plain * 1.05);
        QByteArray g;
        QVERIFY(grams({&box, at(60, 60), 0, {}, {{3, 7, 1, {}}}}, &g) > 0);
        QSet<int> low, high;
        for (const auto &s : GCodeDoc::parse(g).segments)
            if (s.role == GCodeDoc::OuterWall)
                (s.a.z() < 3.05f ? low : high) << s.slot;
        QCOMPARE(low, QSet<int>{0});
        QCOMPARE(high, QSet<int>{1});
        // Farbzone neben einem hoeheren Teil: braucht einen Wechselturm und darf trotzdem slicen.
        const Mesh tall = Mesh::box("b", 20, 20, 12);
        const auto two = slice({&p, {}, {{m, QColor("#000000"), {}}, {m, QColor("#ffffff"), {}}},
                                {{&box, at(60, 60), 0, {}, {{3, 7, 1, {}}}}, {&tall, at(120, 60), 0, {}, {{2, 5, -1, {{"sparse_infill_density", "90%"}}}}}}, {}, {}, {}});
        QVERIFY2(two.error.isEmpty(), qPrintable(two.error));
        QSet<int> above;
        for (const auto &s : GCodeDoc::parse(two.gcode).segments)
            if (s.role == GCodeDoc::OuterWall && s.a.z() > 3.05f && s.a.x() < 100)
                above << s.slot;
        QCOMPARE(above, QSet<int>{1});
        // Farbe in der Mitte: unten, oben und das Gesamtgewicht bleiben wie beim einfarbigen Teil.
        const double striped = grams({&box, at(60, 60), 0, {}, {{2, 4, 1, {}}}}, &g);
        QVERIFY(striped > 0);
        double top = 0;
        QMap<int, QSet<int>> bands;
        for (const auto &s : GCodeDoc::parse(g).segments)
            if (s.role == GCodeDoc::OuterWall) {
                top = qMax<double>(top, s.a.z());
                bands[s.a.z() < 2.05f ? 0 : s.a.z() < 4.05f ? 1 : 2] << s.slot;
            }
        QVERIFY(qAbs(top - 6) < .11);
        QCOMPARE(bands[0], QSet<int>{0});
        QCOMPARE(bands[1], QSet<int>{1});
        QCOMPARE(bands[2], QSet<int>{0});
        const auto paused = PostProcess::withPauses(g, "kobra-s1", {{2, false}});
        QCOMPARE(paused.count("M601 ; Lamina"), 1);
        QVERIFY(PostProcess::withPauses(g, "prusa-mini", {{2, true}}).contains("M600 ; Lamina"));
    }

    // --- Bemalung ---
    static double areaOf(const Mesh &m, int value)
    {
        double a = 0;
        for (qsizetype i = 0; i < m.triangles(); ++i)
            if (m.paint.value(i) == value)
                a += double(QVector3D::crossProduct(m.v[i * 3 + 1] - m.v[i * 3], m.v[i * 3 + 2] - m.v[i * 3]).length()) / 2;
        return a;
    }
    static int openEdges(const Mesh &m)
    {
        QHash<QString, int> e;
        const auto k = [](const QVector3D &p) { return QStringLiteral("%1 %2 %3").arg(double(p.x()), 0, 'g', 9).arg(double(p.y()), 0, 'g', 9).arg(double(p.z()), 0, 'g', 9); };
        for (qsizetype i = 0; i < m.triangles(); ++i)
            for (int j = 0; j < 3; ++j) {
                const auto a = k(m.v[i * 3 + j]), b = k(m.v[i * 3 + (j + 1) % 3]);
                ++e[a + "|" + b];
                --e[b + "|" + a];
            }
        return int(std::count_if(e.begin(), e.end(), [](int n) { return n != 0; }));
    }
    void brushKeepsTheMeshClosed()
    {
        Mesh m = Mesh::box("a", 60, 60, 20);
        const double volume = m.volume();
        QVERIFY(Paint::brush(&m, {30, 30, 20}, {30, 30, 20}, {0, 0, 1}, 6, 1, 2));
        QCOMPARE(openEdges(m), 0);
        QVERIFY(qAbs(m.volume() - volume) < .5);
        QVERIFY2(qAbs(areaOf(m, 2) - M_PI * 36) < 6, qPrintable(QString::number(areaOf(m, 2))));
        for (int i = 0; i < 12; ++i) // langer Strich bis ueber die Kante
            Paint::brush(&m, {30 + i * 2.5f, 30, 20}, {32.5f + i * 2.5f, 30, 20}, {0, 0, 1}, 3, .75f, 1);
        QCOMPARE(openEdges(m), 0);
        QVERIFY(qAbs(m.volume() - volume) < .5);
        QVERIFY2(m.triangles() < 20000, qPrintable(QString::number(m.triangles())));
        QVERIFY(!Paint::brush(&m, {30, 30, 0}, {30, 30, 0}, {0, 0, 1}, 3, .75f, 1)); // Rueckseite bleibt sauber
        // Wieder weg
        for (int i = 0; i < 12; ++i)
            Paint::brush(&m, {30 + i * 2.5f, 30, 20}, {32.5f + i * 2.5f, 30, 20}, {0, 0, 1}, 8, 2, 0);
        QCOMPARE(areaOf(m, 1), 0.);
    }
    void floodStopsAtEdgesAndColours()
    {
        Mesh m = Mesh::box("a", 30, 20, 10);
        QVERIFY(Paint::flood(&m, {10, 10, 10}, {0, 0, 1}, 25, 2));
        QCOMPARE(areaOf(m, 2), 600.);
        QVERIFY(Paint::flood(&m, {0, 5, 5}, {-1, 0, 0}, 180, 3)); // alles ausser der Oberseite
        QCOMPARE(areaOf(m, 2), 600.);
        QCOMPARE(areaOf(m, 3), 2200. - 600);
        QVERIFY(!Paint::flood(&m, {10, 10, 10}, {0, 0, 1}, 25, 2));
        Mesh ball = Shape::ball(30);
        QVERIFY(Paint::flood(&ball, {0, 0, 0}, {0, 0, 0}, 25, 1));
        QVERIFY(ball.painted());
        const auto h = Shape::cut(m, {}, 5); // Schneiden nimmt die Farbe mit
        QCOMPARE(areaOf(h.upper, 2), 600.);
        QCOMPARE(areaOf(h.upper, 0), 600.);
        QCOMPARE(h.lower.paint.size(), h.lower.triangles());
        QCOMPARE(areaOf(Shape::mirrored(m, 0), 2), 600.);
    }
    // Hoechster Punkt der Extrusion je Stelle, grob gerastert: so sieht man die Stufen einer Rampe.
    static double roughness(const QByteArray &g, double x0, double x1, double y0, double y1, double z0, double tan)
    {
        const auto doc = GCodeDoc::parse(g);
        QMap<int, double> top;
        for (const auto &s : doc.segments) {
            const int n = qMax(1, int((s.b - s.a).length() / .1));
            for (int i = 0; i <= n; ++i) {
                const auto p = s.a + (s.b - s.a) * float(i) / float(n);
                if (p.x() > x0 && p.x() < x1 && p.y() > y0 && p.y() < y1)
                    for (int k = int((p.y() - s.width / 2) / .2); k <= int((p.y() + s.width / 2) / .2); ++k)
                        top[k] = qMax(top.value(k), double(p.z())); // eine Bahn ist breiter als das Raster
            }
        }
        double lo = 1e9, hi = -1e9;
        for (auto it = top.begin(); it != top.end(); ++it) {
            if (it.key() * .2 < y0 + .6 || it.key() * .2 > y1 - .6)
                continue;
            const double d = it.value() - z0 - ((it.key() + .5) * .2 - y0) * tan;
            lo = qMin(lo, d);
            hi = qMax(hi, d);
        }
        return hi - lo;
    }
    void slopesGetSmooth()
    {
        if (Engine::find().isEmpty())
            QSKIP("Keine Engine");
        const Mesh ramp = Shape::ramp(16, 2);
        QCOMPARE(Analysis::of(ramp, {}).openEdges, 0);
        for (const char *id : {"kobra-s1", "prusa-mini"}) {
            const auto &p = *lib.printer(id);
            const Slot slot{p.materials[0].toObject()["id"].toString(), QColor("#ff5a36"), {}};
            QMap<QString, Result> r;
            for (const QString mode : {"0", "1", "2"}) {
                RecipeState s;
                s.manual["lamina_slopes"] = mode;
                r[mode] = slice({&p, s, {slot}, {{&ramp, at(60, 60), 0, {}, {}}}, {}, {}, {}});
                QVERIFY2(r[mode].error.isEmpty(), qPrintable(r[mode].error));
                qDebug() << id << mode << roughness(r[mode].gcode, 63, 73, 64, 76, 1.2 + 4 * qTan(qDegreesToRadians(10.)), qTan(qDegreesToRadians(10.))) << SliceStats::parse(r[mode].gcode).seconds;
            }
            const auto bumps = [&](const char *m) { return roughness(r[m].gcode, 63, 73, 64, 76, 1.2 + 4 * qTan(qDegreesToRadians(10.)), qTan(qDegreesToRadians(10.))); };
            QVERIFY2(bumps("0") > .17, qPrintable(QString::number(bumps("0"))));
            QVERIFY2(bumps("1") < .12, qPrintable(QString::number(bumps("1"))));
            QVERIFY2(bumps("2") < .05, qPrintable(QString::number(bumps("2"))));
            QVERIFY(!r["0"].gcode.contains("Lamina Glattzug") && !r["1"].gcode.contains("Lamina Glattzug"));
            QVERIFY(SliceStats::parse(r["2"].gcode).seconds > SliceStats::parse(r["0"].gcode).seconds + 60);
        }
    }
    // Die Duese darf beim Ueberziehen nirgends in etwas Gedrucktes fahren und muss alles so hinterlassen, wie sie es fand.
    void glideStaysClear()
    {
        if (Engine::find().isEmpty())
            QSKIP("Keine Engine");
        Mesh scene = Shape::ball(40); // Kuppel, dicht daneben ein hoher Klotz
        auto block = Mesh::box({}, 12, 40, 30);
        const Mesh ramp = Shape::ramp(16, 1);
        for (const char *id : {"kobra-s1", "prusa-mini"}) {
            const auto &p = *lib.printer(id);
            RecipeState s;
            s.supports = true;
            s.manual["lamina_slopes"] = "2";
            const auto r = slice({&p, s, {{p.materials[0].toObject()["id"].toString(), QColor("#ff5a36"), {}}},
                                  {{&scene, at(70, 90), 0, {}, {}}, {&block, at(91, 70), 0, {}, {}}, {&ramp, at(105, 72), 0, {}, {}}}, {}, {}, {}});
            QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
            QVERIFY(r.gcode.contains("Lamina Glattzug"));
            QHash<QPair<int, int>, float> printed; // 0,5 mm Raster
            double x = 0, y = 0, z = 0, held = 0, atStart = 0, home[3] = {};
            bool gliding = false, custom = true;
            int strokes = 0;
            for (const auto &raw : r.gcode.split('\n')) {
                if (raw.startsWith(";TYPE:"))
                    custom = raw == ";TYPE:Custom";
                if (raw.startsWith("; Lamina Glattzug bis")) {
                    gliding = true;
                    atStart = held;
                    home[0] = x; home[1] = y; home[2] = z;
                } else if (raw.startsWith("; Lamina Glattzug Ende")) {
                    gliding = false;
                    QVERIFY(qAbs(held - atStart) < 1e-3);
                    QVERIFY(qAbs(x - home[0]) + qAbs(y - home[1]) + qAbs(z - home[2]) < .01);
                }
                if (!raw.startsWith("G1 "))
                    continue;
                double nx = x, ny = y, nz = z, e = 0;
                for (const auto &w : raw.split(';')[0].split(' ')) {
                    const double v = w.mid(1).toDouble();
                    if (w.startsWith('X')) nx = v;
                    if (w.startsWith('Y')) ny = v;
                    if (w.startsWith('Z')) nz = v;
                    if (w.startsWith('E')) e = v;
                }
                const bool moves = nx != x || ny != y;
                if (gliding) {
                    QVERIFY(nz > .2);
                    if (moves) {
                        ++strokes;
                        for (int k = 0; k < 24; ++k)
                            for (double d = 1; d < 8; d += .5) {
                                const auto it = printed.find({qRound((nx + d * qCos(k * M_PI / 12)) * 2), qRound((ny + d * qSin(k * M_PI / 12)) * 2)});
                                // 45 Grad Kegel, dazu eine halbe Rasterweite Spiel. Ab vier Millimetern zaehlt die Hoehe des Heizblocks.
                                if (it != printed.end())
                                    QVERIFY2(*it <= nz + qMin(d, 3.) + .45, qPrintable(QString("%1 %2 %3: %4 in %5 mm").arg(nx).arg(ny).arg(nz).arg(*it).arg(d)));
                            }
                    }
                } else if (e > 0 && moves && !custom) {
                    const int n = qMax(1, int(std::hypot(nx - x, ny - y) / .25));
                    for (int i = 0; i <= n; ++i) {
                        auto &h = printed[{qRound((x + (nx - x) * i / n) * 2), qRound((y + (ny - y) * i / n) * 2)}];
                        h = qMax(h, float(qMax(z, nz)));
                    }
                }
                if (!moves || e < 0)
                    held = qMax(0., held - e);
                x = nx; y = ny; z = nz;
            }
            QVERIFY(strokes > 500);
        }
    }
    void layersFollowTheShape()
    {
        QVERIFY(Analysis::layerHeights(Mesh::box("w", 20, 20, 20), .2, .2, .08, 4).isEmpty());
        const Mesh ball = Shape::ball(40);
        const auto h = Analysis::layerHeights(ball, .2, .28, .08, 4);
        QVERIFY(h.size() > 20 && h.size() % 2 == 0);
        for (int i = 2; i < h.size(); i += 2)
            QVERIFY(h[i] >= h[i - 2] && h[i + 1] >= .08 - 1e-9 && h[i + 1] <= .28 + 1e-9);
        if (Engine::find().isEmpty())
            QSKIP("Keine Engine");
        for (const char *id : {"kobra-s1", "prusa-mini"}) {
            const auto &p = *lib.printer(id);
            RecipeState s;
            s.layer = .28;
            s.manual["lamina_adaptive"] = "1";
            const auto r = slice({&p, s, {{p.materials[0].toObject()["id"].toString(), QColor("#ff5a36"), {}}}, {{&ball, at(90, 90), 0, {}, {}}}, {}, {}, {}});
            QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
            const auto z = GCodeDoc::parse(r.gcode).layerZ;
            float thin = 1, thick = 0;
            for (int i = 2; i < z.size(); ++i) {
                thin = qMin(thin, z[i] - z[i - 1]);
                thick = qMax(thick, z[i] - z[i - 1]);
            }
            QVERIFY2(thin < .17f && thick > .25f, qPrintable(QString("%1 %2").arg(thin).arg(thick)));
        }
    }
    void paintCodes()
    {
        // Tabelle CONST_FILAMENTS aus OrcaSlicer
        const QList<QByteArray> known{"", "4", "8", "0C", "1C", "2C", "3C", "4C", "5C", "6C", "7C", "8C", "9C", "AC", "BC", "CC", "DC", "EC"};
        const QVector3D t[3] = {{0, 0, 0}, {8, 0, 0}, {0, 8, 0}};
        for (int i = 1; i < known.size(); ++i) {
            QCOMPARE(Paint::code(quint8(i)), known[i]);
            Mesh m;
            QVERIFY(Paint::decode(known[i], t, 9, &m));
            QCOMPARE(m.paint, QVector<quint8>{quint8(i)});
        }
        Mesh far;
        QVERIFY(Paint::decode("0FC", t, 1, &far));
        QCOMPARE(int(far.paint[0]), 18);
        Mesh m; // drei Farben an den Ecken, so schreibt es OrcaSlicer selbst
        QVERIFY(Paint::decode("48" "0C" "48" "5" "3", t, 9, &m));
        QCOMPARE(m.triangles(), 5);
        QCOMPARE(areaOf(m, 1) + areaOf(m, 2) + areaOf(m, 3), 32.);
        for (const QByteArray bad : {"", "3", "F3", "443", "X", "444", "D"}) {
            Mesh b;
            QVERIFY(!Paint::decode(bad, t, 1, &b));
            QCOMPARE(b.triangles(), 1);
        }
    }
    static QString zipped(const QTemporaryDir &dir, const QMap<QString, QByteArray> &files)
    {
        const QString p = dir.filePath("a.3mf");
        QFile f(p);
        f.open(QIODevice::WriteOnly);
        QBuffer b;
        b.open(QIODevice::WriteOnly);
        QZipWriter z(&b);
        for (auto it = files.begin(); it != files.end(); ++it)
            z.addFile(it.key(), it.value());
        z.close();
        f.write(b.data());
        return p;
    }
    void coloursFromOther3mf()
    {
        QTemporaryDir dir;
        const QByteArray points = "<vertices><vertex x='0' y='0' z='0'/><vertex x='9' y='0' z='0'/><vertex x='0' y='9' z='0'/><vertex x='0' y='0' z='9'/></vertices>";
        const auto file = [&](const QByteArray &res, const QByteArray &t, const QByteArray &object = "<object id='2'><components><component objectid='1'/></components></object>") {
            return "<model unit='millimeter' xmlns='a' xmlns:slic3rpe='b' xmlns:m='c'><resources>" + res + "<object id='1'><mesh>" + points + "<triangles>" + t
                + "</triangles></mesh></object>" + object + "</resources><build><item objectid='" + (object.isEmpty() ? "1" : "2") + "'/></build></model>";
        };
        QString error;
        Mesh::Extras x;
        // Orca und Bambu: gemalte Flaeche, ein geteiltes Dreieck, Rest in der Spule des Teils
        auto m = Mesh::load(zipped(dir, {{"3D/3dmodel.model", file("", "<triangle v1='0' v2='2' v3='1' paint_color='8'/><triangle v1='0' v2='1' v3='3' paint_color='48483'/><triangle v1='1' v2='2' v3='3'/><triangle v1='0' v2='3' v3='2'/>")},
            {"Metadata/model_settings.config", "<config><object id='2'><metadata key='extruder' value='1'/><part id='1' subtype='normal_part'><metadata key='extruder' value='3'/></part></object></config>"},
            {"Metadata/project_settings.config", "{\"filament_colour\":[\"#FF0000\",\"#00FF00FF\",\"#0000FF\"]}"}}), &error, &x);
        QCOMPARE(m.size(), 1);
        QCOMPARE(x.palette, (QVector<QColor>{QColor("#FF0000"), QColor("#00FF00"), QColor("#0000FF")}));
        QCOMPARE(openEdges(m[0]), 0);
        QVERIFY(m[0].triangles() > 7);
        QCOMPARE(areaOf(m[0], 2), 40.5 + 20.25);
        QCOMPARE(areaOf(m[0], 1), 20.25);
        QVERIFY(areaOf(m[0], 3) > 95);
        // Hilfskoerper gehoeren nicht zum Modell
        QVERIFY(Mesh::load(zipped(dir, {{"3D/3dmodel.model", file("", "<triangle v1='0' v2='2' v3='1'/>")},
            {"Metadata/model_settings.config", "<config><object id='2'><part id='1' subtype='modifier_part'/></object></config>"}}), &error, &x).isEmpty());
        QVERIFY(x.leftOut);
        // PrusaSlicer: Koerper als Dreiecksbereiche
        m = Mesh::load(zipped(dir, {{"3D/3dmodel.model", file("", "<triangle v1='0' v2='2' v3='1'/><triangle v1='0' v2='1' v3='3'/><triangle v1='1' v2='2' v3='3' slic3rpe:mmu_segmentation='0C'/><triangle v1='0' v2='3' v3='2'/>", "")},
            {"Metadata/Slic3r_PE_model.config", "<config><object id='1'><metadata type='object' key='extruder' value='1'/><volume firstid='0' lastid='1'><metadata type='volume' key='extruder' value='2'/></volume><volume firstid='2' lastid='3'/></object></config>"},
            {"Metadata/Slic3r_PE.config", "; extruder_colour = #111111;#222222;#333333\n; filament_colour = #FF8000;#00FF00;#0000FF\n"}}), &error, &x);
        QCOMPARE(m.size(), 1);
        QCOMPARE(m[0].paint, (QVector<quint8>{2, 2, 3, 1}));
        QCOMPARE(x.palette[0], QColor("#FF8000"));
        // 3MF-Standard: Farbgruppen
        m = Mesh::load(zipped(dir, {{"3D/3dmodel.model", file("<m:colorgroup id='7'><m:color color='#FF0000FF'/><m:color color='#0000FFFF'/></m:colorgroup>",
            "<triangle v1='0' v2='2' v3='1' pid='7' p1='0'/><triangle v1='0' v2='1' v3='3' pid='7' p1='1'/><triangle v1='1' v2='2' v3='3' pid='7' p1='1'/><triangle v1='0' v2='3' v3='2' pid='7' p1='1'/>", "")}}), &error, &x);
        QCOMPARE(m[0].paint, (QVector<quint8>{1, 2, 2, 2}));
        QCOMPARE(x.palette, (QVector<QColor>{QColor("#FF0000"), QColor("#0000FF")}));
    }
    void zip64Opens()
    {
        // So packen Pythons zipfile und PrusaSlicer: grosse Felder voll, Werte im Zusatzfeld.
        QTemporaryDir dir;
        const auto p = zipped(dir, {{"3D/3dmodel.model", "<model unit='millimeter'><resources><object id='1'><mesh><vertices><vertex x='0' y='0' z='0'/><vertex x='9' y='0' z='0'/><vertex x='0' y='9' z='0'/></vertices><triangles><triangle v1='0' v2='1' v3='2'/></triangles></mesh></object></resources><build><item objectid='1'/></build></model>"}});
        QFile f(p);
        QVERIFY(f.open(QIODevice::ReadWrite));
        QByteArray d = f.readAll();
        const auto le = [](auto v) { QByteArray b(sizeof v, 0); qToLittleEndian(v, b.data()); return b; };
        const auto dir1 = d.indexOf(QByteArray("PK\1\2", 4)), end = d.indexOf(QByteArray("PK\5\6", 4));
        QByteArray entry = d.mid(dir1, end - dir1), tail = d.mid(end);
        const auto packed = qFromLittleEndian<quint32>(entry.constData() + 20), size = qFromLittleEndian<quint32>(entry.constData() + 24);
        const int name = qFromLittleEndian<quint16>(entry.constData() + 28);
        QCOMPARE(int(qFromLittleEndian<quint16>(entry.constData() + 30)), 0);
        entry.replace(20, 8, QByteArray(8, '\xff')).replace(42, 4, QByteArray(4, '\xff')).replace(30, 2, le(quint16(28)));
        entry[6] = 45;
        entry.insert(46 + name, le(quint16(1)) + le(quint16(24)) + le(quint64(size)) + le(quint64(packed)) + le(quint64(0)));
        const QByteArray wide = QByteArray("PK\6\6", 4) + le(quint64(44)) + le(quint16(45)) + le(quint16(45)) + QByteArray(8, 0) + le(quint64(1)) + le(quint64(1))
            + le(quint64(entry.size())) + le(quint64(dir1));
        tail.replace(16, 4, QByteArray(4, '\xff'));
        f.resize(0);
        f.write(d.left(dir1) + entry + wide + QByteArray("PK\6\7", 4) + QByteArray(4, 0) + le(quint64(dir1 + entry.size())) + le(quint32(1)) + tail);
        f.close();
        QString error;
        QCOMPARE(Mesh::load(p, &error).size(), 1);
    }
    void paintSurvivesTheProject()
    {
        QTemporaryDir dir;
        Mesh m = Mesh::box("a", 30, 30, 10);
        Paint::brush(&m, {15, 15, 10}, {15, 15, 10}, {0, 0, 1}, 5, 1, 2);
        Project p, q;
        p.meshes = {m, Mesh::box("b", 5, 5, 5)};
        p.state = {{"format", 1}, {"meshes", 2}};
        QString error;
        QVERIFY(p.save(dir.filePath("a.lamina"), &error));
        QVERIFY(Project::load(dir.filePath("a.lamina"), &q, &error));
        QCOMPARE(q.meshes[0].paint, m.paint);
        QVERIFY(!q.meshes[1].painted());
    }
    void paintReachesTheFile()
    {
        if (Engine::find().isEmpty())
            QSKIP("Keine Engine");
        const auto &p = *lib.printer("kobra-s1");
        const auto id = p.materials[0].toObject()["id"].toString();
        Mesh box = Mesh::box("a", 30, 30, 6);
        Paint::flood(&box, {15, 0, 3}, {0, -1, 0}, 25, 2);  // Vorderseite
        Paint::flood(&box, {30, 15, 3}, {1, 0, 0}, 25, 3);  // rechts
        Paint::flood(&box, {0, 15, 3}, {-1, 0, 0}, 25, 7);  // Spule gibt es nicht: Farbe des Teils
        Paint::brush(&box, {15, 30, 3}, {15, 30, 3}, {0, 1, 0}, 2, .5f, 2); // Punkt hinten
        const Mesh tall = Mesh::box("b", 20, 20, 12);
        const auto r = slice({&p, {}, {{id, QColor("#000000"), {}}, {id, QColor("#ffffff"), {}}, {id, QColor("#ff0000"), {}}},
                              {{&box, at(60, 60), 0, {{"wall_loops", "4"}}, {}}, {&tall, at(120, 60), 2, {}, {{4, 8, 1, {}}}}}, {}, {}, {}});
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QMap<QString, QSet<int>> seen;
        bool tower = false, dot = false;
        for (const auto &s : GCodeDoc::parse(r.gcode).segments) {
            tower |= s.role == GCodeDoc::Tower;
            if (s.role != GCodeDoc::OuterWall)
                continue;
            const float len = (s.b - s.a).length(), z = s.a.z();
            const bool alongX = qAbs(s.b.y() - s.a.y()) < .01f, alongY = qAbs(s.b.x() - s.a.x()) < .01f;
            if (s.a.x() > 100) {
                seen[z < 4.05f ? "b unten" : z < 8.05f ? "b mitte" : "b oben"] << s.slot;
            } else if (len > 15 && z > .3f && z < 5.9f) { // erste und letzte Schicht tragen die Farbe von Boden und Deckel
                const float y = s.a.y(), x = s.a.x();
                if (alongX && y < 61) seen["vorn"] << s.slot;
                if (alongY && x > 89) seen["rechts"] << s.slot;
                if (alongY && x < 61) seen["links"] << s.slot;
            } else if (alongX && s.a.y() > 89 && len > 1 && s.slot == 1) {
                dot |= s.a.x() > 71 && s.a.x() < 79 && z > .9f && z < 5.1f;
            }
        }
        QVERIFY(tower);
        QVERIFY(dot);
        QCOMPARE(seen["vorn"], QSet<int>{1});
        QCOMPARE(seen["rechts"], QSet<int>{2});
        QCOMPARE(seen["links"], QSet<int>{0});
        QCOMPARE(seen["b unten"], QSet<int>{2});
        QCOMPARE(seen["b mitte"], QSet<int>{1});
        QCOMPARE(seen["b oben"], QSet<int>{2});
    }

    // Jeder Wert, den Profis setzen koennen, muss in der Datei ankommen.
    void everySettingArrives_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QString>("value");
        for (const auto &s : settings()) {
            if (QByteArray(s.key).startsWith("lamina_"))
                continue; // macht Lamina selbst, siehe slopes
            if (!*s.options)
                QTest::newRow(s.key) << s.key << QString::number(s.min + (s.max - s.min) * (s.max > 100 ? .2 : .4), 'g', 2) + (*s.unit == '%' ? "%" : "");
            for (const auto &o : QString::fromUtf8(s.options).split('|', Qt::SkipEmptyParts))
                QTest::newRow(qPrintable(QString(s.key) + " " + o)) << s.key << o.section('=', 0, 0);
        }
    }
    void everySettingArrives()
    {
        if (Engine::find().isEmpty())
            QSKIP("Keine Engine");
        QFETCH(QString, key);
        QFETCH(QString, value);
        if (setting(key)->max <= 20 && !*setting(key)->options && !value.isEmpty() && setting(key)->unit[0] != 'm')
            value = key == "print_flow_ratio" ? "1.1" : QString::number(qRound(value.toDouble()));
        const Mesh box = Mesh::box("w", 24, 18, 4);
        for (const char *id : {"kobra-s1", "prusa-mini"}) {
            const auto &p = *lib.printer(id);
            RecipeState s;
            s.supports = true;
            s.manual[key] = value;
            const auto r = slice({&p, s, {{p.materials[0].toObject()["id"].toString(), QColor("#ff5a36"), {}}}, {{&box, at(70, 80), 0, {}, {}}}, {}, {}, {}});
            QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
            const auto line = "\n; " + key + " = ";
            const auto i = r.gcode.indexOf(line.toLatin1());
            QVERIFY2(i > 0, "Die Engine kennt den Wert nicht");
            const auto got = QString::fromLatin1(r.gcode.mid(i + line.size(), 60)).section('\n', 0, 0);
            QVERIFY2(got.split(',')[0] == value || qAbs(got.split(',')[0].toDouble() - value.toDouble()) < 1e-3 && value.toDouble() != 0,
                     qPrintable(got + " statt " + value));
        }
    }

    // Jedes Rezept mit einem Teil, das Rundungen, Ueberhaenge und Schraegen hat.
    void heatModel()
    {
        const auto &p = *lib.printer("kobra-s1");
        Thermo::Options o;
        o.stuff = Thermo::stuffOf(p.material("anycubic-pla"), p.bases["PLA"].toObject());
        QCOMPARE(o.stuff.firm, 65.);
        double last = -1;
        for (double q = .5; q <= o.stuff.maxFlow; q += .5) { // mehr Durchfluss, kaelterer Kern, heissere Duese
            QVERIFY(Thermo::unmelted(o.stuff, q) > last);
            QVERIFY(Thermo::nozzleFor(o, q) <= Thermo::nozzleFor(o, q + .5) + 1e-9);
            last = Thermo::unmelted(o.stuff, q);
        }
        QVERIFY(qAbs(Thermo::nozzleFor(o, o.stuff.maxFlow * .7) - o.stuff.nozzle) < .01);
        for (const auto &r : lib.printers()) // nie ausserhalb dessen, was Material und Drucker erlauben
            for (const auto &m : r.materials) {
                Thermo::Options a;
                a.stuff = Thermo::stuffOf(m.toObject(), {});
                a.hottest = r.info["maxNozzle"].toDouble();
                for (const double q : {0., 1., 5., 50.}) {
                    const double t = Thermo::nozzleFor(a, q);
                    QVERIFY(t >= qMin(a.stuff.low, a.stuff.nozzle) - .01 && t <= qMax(qMin(a.stuff.high, a.hottest), a.stuff.nozzle) + .01);
                    QVERIFY(qAbs(t - a.stuff.nozzle) <= 12.01);
                }
            }
    }
    // Der Rechenkern darf nur Tempo, Luft und Temperatur aendern, niemals Wege oder Material.
    void heatKeepsThePath_data()
    {
        QTest::addColumn<QString>("printer");
        QTest::addColumn<QString>("material");
        QTest::addColumn<double>("width");
        QTest::newRow("S1 PLA schmal") << "kobra-s1" << "anycubic-pla" << 5.;
        QTest::newRow("S1 PLA breit") << "kobra-s1" << "anycubic-pla" << 40.;
        QTest::newRow("S1 ABS schmal") << "kobra-s1" << "anycubic-abs" << 8.;
        QTest::newRow("MINI PLA schmal") << "prusa-mini" << "prusament-pla" << 5.;
        QTest::newRow("MINI PETG") << "prusa-mini" << "prusament-petg" << 14.;
    }
    void heatKeepsThePath()
    {
        if (Engine::find().isEmpty())
            QSKIP("Keine Engine");
        QFETCH(QString, printer);
        QFETCH(QString, material);
        QFETCH(double, width);
        const auto &p = *lib.printer(printer);
        QVERIFY(!p.material(material).isEmpty());
        const Mesh box = Mesh::box("Turm", float(width), float(width), 15);
        RecipeState s;
        s.manual["lamina_thermo"] = "0";
        const auto plain = slice({&p, s, {{material, QColor("#ff5a36"), {}}}, {{&box, at(90, 90), 0}}, {}, {}, {}});
        QVERIFY2(plain.error.isEmpty(), qPrintable(plain.error));
        QVERIFY(!plain.gcode.contains("Lamina Rechenkern"));
        const auto base = Recipe::filament(p, {material, {}, {}});
        for (const bool hard : {false, true}) {
            Thermo::Options o;
            o.stuff = Thermo::stuffOf(p.material(material), base);
            if (hard) { // schlechte Kuehlung: Jetzt muss er bremsen
                o.stuff.fanMin = 0;
                o.stuff.fanMax = 10;
            }
            o.enclosed = p.info["enclosed"].toBool();
            Thermo::Report r;
            const auto g = Thermo::run(plain.gcode, o, &r);
            const auto words = [](const QByteArray &code, QByteArrayList *path, double *fastest) {
                bool custom = true;
                double feed = 0;
                int layer = 0;
                for (const auto &l : code.split('\n')) {
                    if (l.startsWith(";TYPE:"))
                        custom = l == ";TYPE:Custom";
                    layer += l == ";LAYER_CHANGE";
                    if (!l.startsWith("G1 ")) {
                        if (!l.startsWith("M106 S") && !l.startsWith("M107") && !l.startsWith("M104 ") && !l.startsWith("M73 ") && !l.startsWith("; ") && !l.isEmpty())
                            *path << l;
                        continue;
                    }
                    QByteArrayList keep;
                    bool lays = false, xy = false;
                    for (const auto &w : l.split(' ')) {
                        if (w.startsWith('F')) { feed = w.mid(1).toDouble() / 60; continue; }
                        lays |= w.startsWith('E') && w.mid(1).toDouble() > 0;
                        xy |= w.startsWith('X') || w.startsWith('Y');
                        keep << w;
                    }
                    if (keep.size() > 1)
                        *path << keep.join(' ');
                    if (lays && xy && !custom && layer > 8)
                        *fastest = qMax(*fastest, feed);
                }
            };
            // Auch ohne den Kommentar der Engine vor dem Endcode muss die Heizung ausgehen.
            for (const auto &code : {g, Thermo::run(QByteArray(plain.gcode).replace("; filament end gcode", ";"), o)})
                QVERIFY(code.mid(code.lastIndexOf("\nM104 S")).startsWith("\nM104 S0"));
            QByteArrayList a, b;
            double fast = 0, slow = 0;
            words(plain.gcode, &a, &fast);
            words(g, &b, &slow);
            QCOMPARE(b.size(), a.size());
            for (int i = 0; i < a.size(); ++i)
                QCOMPARE(b[i], a[i]);
            QVERIFY(slow <= fast + .01);
            QVERIFY(r.layers.size() > 50);
            for (int i = 1; i < r.layers.size(); ++i) {
                const auto &l = r.layers[i];
                QVERIFY(l.nozzle >= qMin(o.stuff.low, o.stuff.nozzle) - .6 && l.nozzle <= qMax(o.stuff.high, o.stuff.nozzle) + .6);
                QVERIFY(l.slowed <= 1.0001 && l.slowed > .05);
                if (i > o.stuff.fanOff + 12)
                    QVERIFY(l.fan >= o.stuff.fanMin - .01 && l.fan <= o.stuff.fanMax + .01);
                if (i > 2)
                    QVERIFY(qAbs(l.nozzle - r.layers[i - 1].nozzle) <= .51);
            }
            QVERIFY(qAbs(SliceStats::parse(g).seconds - SliceStats::parse(plain.gcode).seconds - r.added) < 2);
            if (hard && printer == "kobra-s1") // der MINI+ druckt den schmalen Turm schon mit kleinstem Tempo
                QVERIFY2(r.added > 30 && slow < fast, qPrintable(QString::number(r.added)));
            qInfo().noquote() << QTest::currentDataTag() << (hard ? "ohne Luft" : "") << qRound(r.added) << "s dazu," << r.coolest << "bis" << r.hottest << "Grad";
        }
    }
    void hardwareFits()
    {
        for (const auto &p : lib.printers()) {
            const auto same = Rig::fit(p, {.4, "brass", "textured"});
            QCOMPARE(same.process, p.process);
            QCOMPARE(same.anchors, p.anchors);
            QCOMPARE(same.recipes, p.recipes);
            QCOMPARE(same.machine["nozzle_type"].toString(), "brass");
            QCOMPARE(same.info["layers"].toArray().size(), 6);
            for (const double d : Rig::nozzles()) {
                const auto r = Rig::fit(p, {d, "hardened", "smooth"});
                const auto layers = r.info["layers"].toArray();
                QVERIFY(layers.size() >= 4);
                for (const auto &l : layers)
                    QVERIFY(l.toDouble() > .03 && l.toDouble() <= d * .8);
                for (const auto &v : r.recipes) // jedes Rezept nutzt eine Schichthoehe, die es auch gibt
                    QVERIFY(std::any_of(layers.begin(), layers.end(), [&](const QJsonValue &l) { return qAbs(l.toDouble() - v.toObject()["layer"].toDouble()) < 1e-6; }));
            }
            // Vergleich mit den Profilen des S1 Max fuer 0,6 und 0,25 mm
            const auto wide = Rig::fit(p, {.6, "brass", "textured"}), fine = Rig::fit(p, {.25, "brass", "textured"});
            if (p.id == "kobra-s1") {
                QCOMPARE(wide.process["outer_wall_line_width"].toString(), "0.62");
                QCOMPARE(fine.process["outer_wall_line_width"].toString(), "0.27");
                QCOMPARE(wide.process["initial_layer_print_height"].toString(), "0.3");
                QCOMPARE(fine.process["initial_layer_print_height"].toString(), "0.15");
                QCOMPARE(wide.info["layers"].toArray(), QJsonArray({.12, .18, .24, .3, .36, .42}));
                const double flow = fine.material("anycubic-pla")["values"].toObject()["maxFlow"].toDouble();
                QVERIFY2(flow > 1.5 && flow < 2.6, qPrintable(QString::number(flow)));
            }
        }
        const auto &p = *lib.printer("kobra-s1");
        const auto val = [](const Library::Printer &r, const char *id, const char *key) { return r.material(id)["values"].toObject()[QLatin1String(key)].toDouble(); };
        QString fibre, abs;
        for (const auto &m : p.materials) {
            const auto o = m.toObject();
            if (o["class"] == "PLA-CF") fibre = o["id"].toString();
            if (o["class"] == "ABS") abs = o["id"].toString();
        }
        QCOMPARE(Rig::fit(p, {.4, "brass", "textured"}).material(fibre)["level"].toString(), "care");
        QCOMPARE(Rig::fit(p, {.2, "hardened", "textured"}).material(fibre)["level"].toString(), "no");
        const auto notes = Rig::fit(p, {.4, "hardened", "textured"}).material(fibre)["notes"].toArray();
        QVERIFY(std::none_of(notes.begin(), notes.end(), [](const QJsonValue &n) { return n.toString().startsWith("Abrasiv"); }));
        QCOMPARE(Rig::fit(p, {.4, "brass", "effect"}).material(abs)["level"].toString(), "no");
        QCOMPARE(val(Rig::fit(p, {.4, "brass", "cool"}), "bambu-lab-pla-basic", "bed"), 45.);
        QCOMPARE(val(Rig::fit(p, {.4, "hardened", "textured"}), "bambu-lab-pla-basic", "nozzle"), val(p, "bambu-lab-pla-basic", "nozzle") + 5);
        QCOMPARE(Rig::checked({.37, "gold", "holz"}, "prusa-mini"), Rig::stock("prusa-mini"));
        const auto mini = Rig::fit(*lib.printer("prusa-mini"), {.2, "brass", "smooth"}).machine["machine_start_gcode"].toString();
        QVERIFY(mini.contains("G1 X70 E2.000 F") && !mini.contains("E8 F900"));
    }

    // Jede Duese mit jedem Rezept: Die Engine nimmt es an, und nirgends fliesst mehr, als durchpasst.
    void everyNozzleSlices_data()
    {
        QTest::addColumn<QString>("printer");
        QTest::addColumn<double>("nozzle");
        QTest::addColumn<int>("recipe");
        const auto shard = qEnvironmentVariable("LAMINA_SHARD", "0/1").split('/');
        const int part = shard[0].toInt(), of = shard[1].toInt();
        int n = 0;
        for (const auto &p : lib.printers())
            for (const double d : Rig::nozzles())
                for (int i = 0; i < p.recipes.size(); ++i)
                    if (d != .4 && n++ % of == part)
                        QTest::newRow(qPrintable(p.id + " " + QString::number(d) + " " + p.recipes[i].toObject()["id"].toString())) << p.id << d << i;
    }
    void everyNozzleSlices()
    {
        if (Engine::find().isEmpty())
            QSKIP("Keine Engine");
        QFETCH(QString, printer);
        QFETCH(double, nozzle);
        QFETCH(int, recipe);
        const auto p = Rig::fit(*lib.printer(printer), {nozzle, nozzle > .5 ? "hardened" : "copper", "effect"});
        const Mesh ball = Shape::ball(nozzle < .3 ? 8 : 20);
        auto s = state(p.recipes[recipe].toObject());
        const auto id = printer == "kobra-s1" ? "bambu-lab-pla-basic" : "prusament-pla";
        const auto r = slice({&p, s, {{id, QColor("#2ec4d6"), {}}}, {{&ball, at(90, 90), 0}}, {}, {}, {}});
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        // Kleine Kugeln koennen wirklich zu warm bleiben, das darf der Rechenkern sagen.
        for (const auto &w : r.warnings)
            QVERIFY2(w.contains("sehr warm"), qPrintable(w));
        const double limit = p.material(id)["values"].toObject()["maxFlow"].toDouble();
        double x = 0, y = 0, z = 0, f = 0, most = 0;
        bool custom = true;
        for (const auto &raw : r.gcode.split('\n')) {
            if (raw.startsWith(";TYPE:"))
                custom = raw == ";TYPE:Custom";
            if (!raw.startsWith("G1 "))
                continue;
            double nx = x, ny = y, nz = z, e = 0;
            for (const auto &w : raw.split(';')[0].split(' ')) {
                const double v = w.mid(1).toDouble();
                if (w.startsWith('X')) nx = v;
                if (w.startsWith('Y')) ny = v;
                if (w.startsWith('Z')) nz = v;
                if (w.startsWith('E')) e = v;
                if (w.startsWith('F')) f = v / 60;
            }
            const double l = std::hypot(nx - x, ny - y, nz - z);
            if (!custom && e > .0003 && l > .3)
                most = qMax(most, e * 2.405 / l * f);
            x = nx; y = ny; z = nz;
        }
        QVERIFY(most > 0);
        QVERIFY2(most < limit * 1.12 + .02, qPrintable(QString("%1 mm3/s bei Grenze %2").arg(most).arg(limit)));
    }

    void everyRecipeSlices_data()
    {
        QTest::addColumn<QString>("printer");
        QTest::addColumn<int>("recipe");
        for (const auto &p : lib.printers())
            for (int i = 0; i < p.recipes.size(); ++i)
                QTest::newRow(qPrintable(p.id + " " + p.recipes[i].toObject()["id"].toString())) << p.id << i;
    }
    void everyRecipeSlices()
    {
        if (Engine::find().isEmpty())
            QSKIP("Keine Engine");
        QFETCH(QString, printer);
        QFETCH(int, recipe);
        const auto &p = *lib.printer(printer);
        QString error;
        const auto parts = Mesh::load(QStringLiteral(LAMINA_SOURCE "/assets/samples/lamina-turm.stl"), &error);
        QCOMPARE(parts.size(), 1);
        QVector3D lo, hi;
        parts[0].bounds(&lo, &hi);
        auto s = state(p.recipes[recipe].toObject());
        s.supports = s.brim = true;
        const auto id = p.id == "kobra-s1" ? "bambu-lab-pla-basic" : "prusament-pla";
        QVERIFY(!p.material(id).isEmpty());
        const auto r = slice({&p, s, {{id, QColor("#2ec4d6"), {}}}, {{&parts[0], at(90 - lo.x(), 90 - lo.y()), 0}}, {}, {}, {}});
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join('\n')));
        const auto g = GCodeDoc::parse(r.gcode);
        QVERIFY(qAbs(g.layerZ.last() - (hi.z() - lo.z())) < .5);
        const auto t = SliceStats::parse(r.gcode);
        qInfo().noquote() << QTest::currentDataTag() << qRound(t.seconds / 60) << "min" << t.grams << "g";
    }

    // Jedes Material einmal, die Rezepte laufen reihum mit.
    // LAMINA_SHARD=2/6 teilt die Arbeit auf mehrere Prozesse auf.
    void everyMaterialSlices_data()
    {
        QTest::addColumn<QString>("printer");
        QTest::addColumn<int>("material");
        QTest::addColumn<int>("recipe");
        const auto shard = qEnvironmentVariable("LAMINA_SHARD", "0/8").split('/');
        int n = 0;
        for (const auto &p : lib.printers())
            for (int i = 0; i < p.materials.size(); ++i) {
                const auto m = p.materials[i].toObject();
                const int r = i % int(p.recipes.size());
                if (m["level"] == "no" || n++ % shard[1].toInt() != shard[0].toInt())
                    continue;
                QTest::newRow(qPrintable(p.id + " " + m["id"].toString() + " " + p.recipes[r].toObject()["id"].toString())) << p.id << i << r;
            }
    }
    void everyMaterialSlices()
    {
        if (Engine::find().isEmpty())
            QSKIP("Keine Engine");
        QFETCH(QString, printer);
        QFETCH(int, material);
        QFETCH(int, recipe);
        const auto &p = *lib.printer(printer);
        const auto m = p.materials[material].toObject();
        const auto v = m["values"].toObject();
        const Mesh box = Mesh::box("w", 24, 18, 6);
        SliceJob j{&p, state(p.recipes[recipe].toObject()), {{m["id"].toString(), QColor("#ff5a36"), {}}}, {{&box, at(70, 80), 0, {}, {}}}, {}, {}, {}};
        const auto r = slice(j);
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        const auto stats = SliceStats::parse(r.gcode);
        QVERIFY(stats.seconds > 0 && stats.grams > 0 && stats.meters > 0);
        const auto g = GCodeDoc::parse(r.gcode);
        QVERIFY(g.layers() > 10);

        // Temperaturen: gewuenschte kommt vor, nichts liegt ueber der Grenze.
        static const QRegularExpression temp("^(?:M10[49]\\b.*?\\bS|.*\\bEXTRUDER_TEMP=|G9111\\b.*?\\bextruderTemp=|.*heater=extruder target=)(\\d+)", QRegularExpression::MultilineOption);
        const int body = r.gcode.indexOf(";LAYER_CHANGE");
        QVERIFY(body > 0);
        double top = 0;
        QSet<int> seen;
        auto it = temp.globalMatch(QString::fromLatin1(r.gcode));
        while (it.hasNext()) {
            const int t = it.next().captured(1).toInt();
            seen << t;
            top = qMax(top, double(t));
        }
        QVERIFY2(top <= p.info["maxNozzle"].toDouble(), qPrintable(QString::number(top)));
        // Die Profiltemperatur kommt genau bei der Engine an, der Rechenkern bleibt danach in den Grenzen des Materials.
        static const QRegularExpression asked("^; nozzle_temperature = (\\d+)", QRegularExpression::MultilineOption);
        QCOMPARE(asked.match(QString::fromLatin1(r.gcode)).captured(1).toInt(), qRound(v["nozzle"].toDouble()));
        static const QRegularExpression ours("^M104 S(\\d+) ; Lamina Rechenkern", QRegularExpression::MultilineOption);
        int set = 0;
        for (auto o = ours.globalMatch(QString::fromLatin1(r.gcode)); o.hasNext(); ++set) {
            const double t = o.next().captured(1).toDouble(), n = v["nozzle"].toDouble();
            QVERIFY2(t >= qMin(n, v["low"].toDouble(n)) - .5 && t <= qMax(n, v["high"].toDouble(n)) + .5 && qAbs(t - n) <= 12.5, qPrintable(QString::number(t)));
        }
        QVERIFY(set > 0);
        // Am Ende muss die Heizung aus sein.
        QVERIFY(r.gcode.mid(r.gcode.lastIndexOf("\nM104 S")).startsWith("\nM104 S0"));

        // Durchfluss und Lage pruefen an echten Bahnen.
        double flow = 0;
        for (const auto &s : g.segments) {
            if (s.role == GCodeDoc::Other)
                continue;
            for (const auto &q : {s.a, s.b})
                QVERIFY2(q.x() > 50 && q.x() < 114 && q.y() > 60 && q.y() < 118 && q.z() < 6.4f, "Bahn liegt neben dem Teil");
            // Schaeumende Materialien brauchen halb so viel, deshalb zaehlt der Flussfaktor mit.
            const double area = v["ratio"].toDouble()
                * ((s.width - s.height) * s.height + M_PI / 4 * s.height * s.height);
            if (s.role != GCodeDoc::Bridge)
                flow = qMax(flow, area * s.feed);
        }
        const double limit = v["maxFlow"].toDouble();
        QVERIFY2(flow <= limit * 1.12, qPrintable(QStringLiteral("Durchfluss %1 statt hoechstens %2").arg(flow).arg(limit)));
    }
};

QTEST_MAIN(Tests)
#include "tests.moc"
