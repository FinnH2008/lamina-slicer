#include "Settings.h"

namespace {
constexpr const char *YesNo = "1=An|0=Aus";
constexpr Setting Table[] = {
    {"wall_loops", "Wände", "", "Aufbau", 1, 20, "3", "", "Mehr Wände machen stabiler als mehr Füllung."},
    {"top_shell_layers", "Decklagen", "", "Aufbau", 0, 30, "5", "", "Zu wenige lassen die Füllung durchscheinen."},
    {"bottom_shell_layers", "Bodenlagen", "", "Aufbau", 0, 30, "4", "", ""},
    {"sparse_infill_density", "Füllung", "%", "Aufbau", 0, 100, "15%", "", ""},
    {"sparse_infill_pattern", "Füllmuster", "", "Aufbau", 0, 0, "crosshatch", "crosshatch=Kreuzweise|gyroid=Gyroid|grid=Gitter|cubic=Würfel|adaptivecubic=Würfel, angepasst|honeycomb=Waben|lightning=Blitz|concentric=Konzentrisch|rectilinear=Zickzack", "Gyroid trägt in alle Richtungen gleich. Blitz spart am meisten."},
    {"infill_direction", "Füllwinkel", "°", "Aufbau", 0, 180, "45", "", ""},
    {"wall_generator", "Wandberechnung", "", "Aufbau", 0, 0, "classic", "classic=Feste Breite|arachne=Variable Breite", "Variable Breite hilft bei dünnen Wänden und Schrift."},
    {"wall_sequence", "Wandfolge", "", "Aufbau", 0, 0, "inner wall/outer wall", "inner wall/outer wall=Innen zuerst|outer wall/inner wall=Außen zuerst|inner-outer-inner wall=Innen, außen, innen", ""},

    {"seam_position", "Naht", "", "Oberfläche", 0, 0, "aligned", "aligned=In einer Linie|back=Hinten|nearest=Kürzester Weg|random=Verteilt", ""},
    {"seam_slope_type", "Schräge Naht", "", "Oberfläche", 0, 0, "none", "none=Aus|external=Außen|all=Überall", "Lässt die Naht sanft auslaufen. Gut bei runden Teilen."},
    {"ironing_type", "Glätten", "", "Oberfläche", 0, 0, "no ironing", "no ironing=Aus|top=Alle Deckflächen|topmost=Nur ganz oben", "Die Düse bügelt die Decke nach. Dauert länger."},
    // Mit lamina_ beginnt, was Lamina selbst macht. Die Engine bekommt davon nichts zu sehen.
    {"lamina_slopes", "Schrägen", "", "Oberfläche", 0, 0, "1", "0=Stufen lassen|1=Düse folgt der Form|2=Glatt überziehen", "Glatt überziehen druckt eine dünne, schräge Haut über die Stufen."},
    {"lamina_thermo", "Rechenkern", "", "Temperatur und Luft", 0, 0, "1", YesNo, "Rechnet je Schicht Düsentemperatur, Lüfter und Kühlzeit aus."},
    {"lamina_skin_speed", "Tempo beim Überziehen", "mm/s", "Oberfläche", 5, 100, "30", "", ""},
    {"lamina_adaptive", "Feinere Schichten an Schrägen", "", "Oberfläche", 0, 0, "0", YesNo, "Druckt dünner, wo Stufen auffallen, und sonst mit voller Höhe."},
    {"fuzzy_skin", "Raue Haut", "", "Oberfläche", 0, 0, "none", "none=Aus|external=Außen|all=Außen und Löcher", ""},
    {"fuzzy_skin_thickness", "Rauheit", "mm", "Oberfläche", .05, 1, "0.3", "", ""},
    {"top_surface_pattern", "Deckmuster", "", "Oberfläche", 0, 0, "monotonicline", "monotonicline=Linien|monotonic=Zickzack|concentric=Konzentrisch|hilbertcurve=Hilbertkurve|archimedeanchords=Spirale", ""},
    {"only_one_wall_top", "Oben nur eine Wand", "", "Oberfläche", 0, 0, "1", YesNo, ""},

    {"outer_wall_speed", "Außenwand", "mm/s", "Tempo", 5, 600, "120", "", ""},
    {"inner_wall_speed", "Innenwand", "mm/s", "Tempo", 5, 600, "150", "", ""},
    {"sparse_infill_speed", "Füllung", "mm/s", "Tempo", 5, 600, "150", "", ""},
    {"internal_solid_infill_speed", "Volle Lagen", "mm/s", "Tempo", 5, 600, "150", "", ""},
    {"top_surface_speed", "Deckfläche", "mm/s", "Tempo", 5, 600, "80", "", ""},
    {"gap_infill_speed", "Lücken", "mm/s", "Tempo", 5, 600, "60", "", ""},
    {"bridge_speed", "Brücken", "mm/s", "Tempo", 5, 200, "30", "", ""},
    {"initial_layer_speed", "Erste Schicht", "mm/s", "Tempo", 5, 200, "30", "", "Langsam haftet besser."},
    {"travel_speed", "Leerfahrt", "mm/s", "Tempo", 20, 600, "150", "", ""},

    {"outer_wall_acceleration", "Außenwand", "mm/s²", "Beschleunigung", 100, 20000, "2500", "", "Weniger dämpft Geisterkonturen."},
    {"inner_wall_acceleration", "Innenwand", "mm/s²", "Beschleunigung", 100, 20000, "4000", "", ""},
    {"top_surface_acceleration", "Deckfläche", "mm/s²", "Beschleunigung", 100, 20000, "1500", "", ""},
    {"default_acceleration", "Alles andere", "mm/s²", "Beschleunigung", 100, 20000, "4000", "", ""},

    {"brim_type", "Rand", "", "Haftung", 0, 0, "auto_brim", "auto_brim=Automatisch|outer_only=Außen|no_brim=Aus", ""},
    {"brim_width", "Randbreite", "mm", "Haftung", 0, 30, "5", "", ""},
    {"brim_object_gap", "Randabstand", "mm", "Haftung", 0, 2, "0.1", "", "Größer löst sich leichter, haftet aber schlechter."},
    {"skirt_loops", "Vorlauf-Runden", "", "Haftung", 0, 10, "0", "", ""},
    {"elefant_foot_compensation", "Elefantenfuß-Ausgleich", "mm", "Haftung", 0, 1, "0.15", "", ""},
    {"raft_layers", "Floß", "Lagen", "Haftung", 0, 10, "0", "", ""},

    {"support_type", "Art", "", "Stützen", 0, 0, "tree(auto)", "tree(auto)=Baum|normal(auto)=Gitter", "Bäume sparen Material und hinterlassen weniger Spuren."},
    {"support_threshold_angle", "Ab Winkel", "°", "Stützen", 5, 90, "30", "", "Kleiner stützt weniger."},
    {"support_on_build_plate_only", "Nur von der Platte", "", "Stützen", 0, 0, "0", YesNo, ""},
    {"support_top_z_distance", "Abstand oben", "mm", "Stützen", 0, 1, "0.2", "", "Größer löst sich leichter, die Unterseite wird rauer."},
    {"support_object_xy_distance", "Abstand seitlich", "mm", "Stützen", 0, 3, "0.35", "", ""},
    {"support_interface_top_layers", "Trennlagen", "", "Stützen", 0, 10, "2", "", ""},

    {"xy_hole_compensation", "Löcher weiten", "mm", "Maße", -1, 1, "0", "", "Positiv macht Löcher größer."},
    {"xy_contour_compensation", "Außenmaß ändern", "mm", "Maße", -1, 1, "0", "", "Negativ macht das Teil kleiner."},
    {"precise_outer_wall", "Präzise Außenwand", "", "Maße", 0, 0, "1", YesNo, ""},
    {"detect_thin_wall", "Dünne Wände erkennen", "", "Maße", 0, 0, "0", YesNo, ""},
    {"print_flow_ratio", "Fluss gesamt", "", "Maße", .5, 1.5, "1", "", "Besser im Feinschliff messen."},
};
}

std::span<const Setting> settings() { return Table; }

const Setting *setting(const QString &key)
{
    for (const auto &s : Table)
        if (key == QLatin1String(s.key))
            return &s;
    return nullptr;
}
