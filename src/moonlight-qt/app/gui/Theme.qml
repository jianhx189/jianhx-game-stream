import QtQuick

QtObject {
    readonly property SystemPalette systemColors: SystemPalette {}
    readonly property bool dark: Qt.styleHints.colorScheme === Qt.Dark ||
                                 (Qt.styleHints.colorScheme !== Qt.Light && systemColors.window.hslLightness < 0.5)
    readonly property bool motion: typeof reduceUiMotion === "undefined" || !reduceUiMotion
    readonly property color canvas: dark ? "#17181b" : "#f6f7fa"
    readonly property color toolbar: dark ? "#212226" : "#eceef3"
    readonly property color surface: dark ? "#25262a" : "#ffffff"
    readonly property color surfaceAlt: dark ? "#33353a" : "#eef0f5"
    readonly property color surfaceHover: dark ? "#3a3d44" : "#e4e8ef"
    readonly property color selected: dark ? "#1c395a" : "#dceaff"
    readonly property color border: dark ? "#484b52" : "#d8dce4"
    readonly property color borderSoft: dark ? "#37393e" : "#dfe2e9"
    readonly property color borderStrong: dark ? "#828994" : "#818999"
    readonly property color text: dark ? "#f5f5f7" : "#1d1d1f"
    readonly property color textSecondary: dark ? "#c4c6cc" : "#494d56"
    readonly property color textTertiary: dark ? "#b3b7c2" : "#575e69"
    readonly property color primary: dark ? "#84bfff" : "#005bbc"
    readonly property color action: dark ? "#0068d6" : "#0062cc"
    readonly property color actionText: "#ffffff"
    readonly property color accent: dark ? "#c6afff" : "#6744b7"
    readonly property color success: dark ? "#79e2a4" : "#17663c"
    readonly property color warning: dark ? "#ffc269" : "#884700"
    readonly property color danger: dark ? "#ff9c9a" : "#ae2723"
    readonly property color dangerSoft: dark ? "#492a2e" : "#ffefef"
    readonly property int radiusCard: 17
    readonly property int radiusControl: 10
    readonly property string fontFamily: "Microsoft YaHei UI"
    readonly property string monoFamily: "Cascadia Mono"
}
