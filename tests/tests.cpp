#include "core/Engine.h"
#include "core/Updater.h"
#include "core/Uploader.h"

#include <QCryptographicHash>
#include <QFile>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

// Kleiner HTTP-Server, der sich merkt, was ein Drucker bekommen haette.
class FakePrinter : public QTcpServer
{
public:
    QByteArray request;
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
                buf->clear();
                const bool ok = user.isEmpty() || authorized();
                s->write(ok ? "HTTP/1.1 201 Created\r\nContent-Length: 2\r\n\r\n{}"
                            : "HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: Digest realm=\"Printer API\", "
                              "nonce=\"abc\"\r\nContent-Length: 0\r\n\r\n");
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
            SliceJob j{&p, s, {{m, QColor("#000000"), {}}, {m, QColor("#ffffff"), {}}}, {{&a, at(60, 60), 0}, {&b, at(100, 60), 1}}, {}, {}, {}};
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

    // Jedes Rezept mit einem Teil, das Rundungen, Ueberhaenge und Schraegen hat.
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
        SliceJob j{&p, state(p.recipes[recipe].toObject()), {{m["id"].toString(), QColor("#ff5a36"), {}}}, {{&box, at(70, 80), 0}}, {}, {}, {}};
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
        QVERIFY2(seen.contains(qRound(v["nozzle"].toDouble())), "Drucktemperatur fehlt in der Datei");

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

QTEST_GUILESS_MAIN(Tests)
#include "tests.moc"
