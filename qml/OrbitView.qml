import QtQuick
import QtQuick3D
import Lamina

// 3D-Ansicht mit Druckbett. Szene in Millimetern, z nach oben.
View3D {
    id: root
    property real yaw: -28
    property real pitch: 32
    property real distance: Math.max(bedW, bedH) * 2.35
    property real lift: 30
    property real homeYaw: -28
    property color lineColor: "white"
    property color plateColor: "#1C36AE"
    property alias bedContent: stuff.data
    readonly property real bedW: App.printer.bed[0]
    readonly property real bedH: App.printer.bed[1]
    signal tapped(real x, real y)

    camera: eye
    environment: SceneEnvironment {
        backgroundMode: SceneEnvironment.Transparent
        antialiasingMode: SceneEnvironment.MSAA
        antialiasingQuality: SceneEnvironment.High
    }
    Behavior on yaw { enabled: !App.calm && !orbit.active; SmoothedAnimation { velocity: 220 } }
    Behavior on distance { enabled: !App.calm; SmoothedAnimation { velocity: 900 } }

    // Punkt auf der Platte unter dem Mauszeiger, in Bettkoordinaten
    function onBed(mx: real, my: real): point {
        const a = mapTo3DScene(Qt.vector3d(mx, my, 0)), b = mapTo3DScene(Qt.vector3d(mx, my, 500))
        const t = a.y / (a.y - b.y)
        return Qt.point(a.x + (b.x - a.x) * t + bedW / 2, -(a.z + (b.z - a.z) * t) + bedH / 2)
    }

    Node {
        position: Qt.vector3d(0, root.lift, 0)
        eulerRotation: Qt.vector3d(-root.pitch, root.yaw, 0)
        PerspectiveCamera { id: eye; z: root.distance; fieldOfView: 32; clipNear: 5; clipFar: 5000 }
        DirectionalLight { eulerRotation: Qt.vector3d(-38, -34, 0); brightness: 0.85; ambientColor: Qt.rgba(0.3, 0.3, 0.34, 1) }
        DirectionalLight { eulerRotation: Qt.vector3d(20, 60, 0); brightness: 0.35 }
    }
    Node {
        eulerRotation.x: -90
        Node {
            id: stuff
            position: Qt.vector3d(-root.bedW / 2, -root.bedH / 2, 0)
            // Platte
            Model {
                source: "#Cube"
                position: Qt.vector3d(root.bedW / 2, root.bedH / 2, -2.2)
                scale: Qt.vector3d((root.bedW + 6) / 100, (root.bedH + 6) / 100, 0.04)
                materials: PrincipledMaterial { baseColor: root.plateColor; roughness: 0.9; lighting: PrincipledMaterial.NoLighting }
            }
            // Raster: feine Linien alle 10 mm, kraeftige alle 50 mm
            Repeater3D {
                model: Math.floor(root.bedW / 10) + 1
                Model {
                    required property int index
                    source: "#Cube"
                    position: Qt.vector3d(index * 10, root.bedH / 2, -0.12)
                    scale: Qt.vector3d(index % 5 ? 0.0025 : 0.007, root.bedH / 100, 0.001)
                    materials: PrincipledMaterial { baseColor: root.lineColor; opacity: index % 5 ? 0.3 : 0.65; lighting: PrincipledMaterial.NoLighting }
                }
            }
            Repeater3D {
                model: Math.floor(root.bedH / 10) + 1
                Model {
                    required property int index
                    source: "#Cube"
                    position: Qt.vector3d(root.bedW / 2, index * 10, -0.12)
                    scale: Qt.vector3d(root.bedW / 100, index % 5 ? 0.0025 : 0.007, 0.001)
                    materials: PrincipledMaterial { baseColor: root.lineColor; opacity: index % 5 ? 0.3 : 0.65; lighting: PrincipledMaterial.NoLighting }
                }
            }
        }
    }

    DragHandler {
        id: orbit
        target: null
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property real y0; property real p0
        onActiveChanged: if (active) { y0 = root.yaw; p0 = root.pitch }
        onTranslationChanged: if (active) {
            root.yaw = y0 - translation.x * 0.35
            root.pitch = Math.max(-10, Math.min(89, p0 + translation.y * 0.3))
        }
    }
    WheelHandler {
        onWheel: e => root.distance = Math.max(60, Math.min(1400, root.distance * Math.pow(0.9988, e.angleDelta.y)))
    }
}
