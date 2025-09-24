import QtQuick 2.15
import QtQuick.Window 2.15
import OsmScout 1.0

Window {
    visible: true
    width: 800
    height: 600
    title: qsTr("libosmscout Qt Quick GLES Map")

    MapQuickView {
        id: map
        anchors.fill: parent
    }

    Text {
        anchors.margins: 10
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        font.pointSize: 12
        color: "black"
        text: "© OpenStreetMap contributors"
        style: Text.Outline
        styleColor: "white"
    }
}
