#pragma once

#include <QtWidgets>
#include <cmath>

namespace Ui {
inline bool dark() { const auto mode = QGuiApplication::styleHints()->colorScheme();
    return mode==Qt::ColorScheme::Dark ||
        (mode==Qt::ColorScheme::Unknown && QGuiApplication::palette().window().color().lightness()<128); }
inline QColor tone(const char *light,const char *night) { return QColor(dark()?night:light); }
inline QColor Primary("#2879d9"), Accent("#8553d2"), Success("#24865a"), Warning("#ad6700"), Danger("#b22b26");
inline QColor muted() { return tone("#575e69","#b3b7c2"); }
inline QIcon navigationIcon(int index) {
    QPixmap pm(40,40); pm.fill(Qt::transparent);
    QPainter p(&pm);p.scale(2.,2.);p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#447ec4"),1.65,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if(index==0){
        p.drawRoundedRect(QRectF(1.5,2.5,17,12),2.4,2.4);
        p.drawLine(QPointF(10,14.5),QPointF(10,18));
        p.drawLine(QPoint(6,18),QPoint(14,18));
    } else if(index==1) {
        for(int j=0;j<4;j++)p.drawLine(3+4*j,17,3+4*j,14-4*j);
    } else {
        for(int j=0;j<3;j++){
            int x=j==1?13:7,y=4+j*6;
            p.drawLine(2,y,x-2,y);p.drawLine(x+2,y,18,y);p.drawEllipse(QPoint(x,y),2,2);
        }
    }
    p.end();pm.setDevicePixelRatio(2);return QIcon(pm);
}

inline QString styleSheet() {
    QString sheet=QStringLiteral(R"(
        QWidget{font-family:'Microsoft YaHei UI';font-size:13px;color:@ink;background:transparent}
        QMainWindow,QDialog,QMenu{background:@canvas}
        QFrame#sidebar{background:@rail;border-right:1px solid @line}
        QFrame#card,QFrame#connectionPanel,QFrame#connectionFooter{background:@paper;border:1px solid @line;border-radius:16px}
        QLabel#brand{font-size:19px;font-weight:700}
        QLabel#title{font-size:25px;font-weight:700}
        QLabel#sidebarSmall,QLabel#small{color:@muted;font-size:12px}
        QLabel#muted,QLabel#connectionHelp{color:@muted;font-size:13px}
        QLabel#metric{font-family:'Segoe UI';font-size:25px;font-weight:600}
        QLabel#sectionTitle,QLabel#connectionLabel,QLabel#connectionSummary{font-size:15px;font-weight:600}
        QLabel#heroTitle,QLabel#routeTitle{font-size:18px;font-weight:600}
        QLabel#pill{color:@blue;background:@selection;border-radius:10px;padding:5px 12px;font-weight:600;font-size:12px}
        QPushButton,QToolButton{background:@fill;color:@ink;border:1px solid transparent;border-radius:9px;padding:6px 13px}
        QPushButton:hover,QToolButton:hover{background:@hover}
        QPushButton:pressed,QToolButton:pressed{background:@line}
        QPushButton#primary,QPushButton#inviteAction{background:@action;color:white;font-weight:600;padding:7px 16px}
        QPushButton#primary:hover,QPushButton#inviteAction:hover{background:#0058b5}
        QPushButton#primary:pressed,QPushButton#inviteAction:pressed{background:#00448e}
        QPushButton#danger{color:@red;background:transparent}
        QPushButton#danger:hover{background:@fill}
        QPushButton#nav{padding:9px 12px;text-align:left;background:transparent;font-size:14px}
        QPushButton#nav:hover{background:@hover}
        QPushButton#nav:checked{background:@selection;color:@blue;font-weight:600}
        QPushButton:disabled,QPushButton#primary:disabled,QPushButton#inviteAction:disabled{background:@fill;color:@muted}
        QPushButton:focus,QPushButton#nav:focus,QToolButton:focus,QLineEdit:focus,QComboBox:focus,QSpinBox:focus,QCheckBox:focus{border:1px solid @blue}
        QPushButton#primary:focus,QPushButton#inviteAction:focus{border:2px solid @ink}
        QLineEdit,QSpinBox,QComboBox{background:@fill;border:1px solid @line;border-radius:8px;padding:7px;min-width:88px}
        QSpinBox#mappingPort{min-width:68px}
        QTabBar#connectionTabs{background:@fill;border-radius:10px;padding:3px}
        QTabBar#connectionTabs::tab{color:@muted;padding:7px 25px;border:1px solid transparent;border-radius:8px}
        QTabBar#connectionTabs::tab:hover{background:@hover}
        QTabBar#connectionTabs::tab:selected{color:@ink;background:@paper;border-color:@line;font-weight:600}
        QTabBar#connectionTabs::tab:focus{border-color:@blue}
        QWidget#mappingTable{background:@canvas;border:1px solid @line;border-radius:9px}
        QCheckBox{spacing:8px;padding:4px 0;border:1px solid transparent}
        QCheckBox::indicator{width:16px;height:16px;background:@paper;border:1px solid @edge;border-radius:5px}
        QCheckBox::indicator:hover{border-color:@blue}
        QCheckBox::indicator:checked{width:10px;height:10px;background:@paper;border:4px solid @action;border-radius:5px}
        QCheckBox:disabled{color:@muted}
        QAbstractItemView,QMenu{background:@paper;border:1px solid @line;color:@ink;selection-background-color:@selection;selection-color:@blue}
        QMenu::item{padding:7px 16px}
        QMenu::item:selected{color:@blue;background:@selection}
        QHeaderView::section{background:@fill;color:@muted;border:0;padding:9px;text-align:left}
        QPlainTextEdit{background:@canvas;border:1px solid @line;border-radius:10px;font-family:Consolas;font-size:13px;padding:12px}
        QScrollArea{border:0}
        QScrollBar:vertical{background:transparent;width:9px}
        QScrollBar::handle:vertical{background:@edge;border-radius:4px;min-height:30px}
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0}
        QToolTip{background:@paper;color:@ink;border:1px solid @line;padding:7px}
    )");
    const auto apply=[&](const char *key,const char *light,const char *night){sheet.replace(key,dark()?night:light);};
    apply("@canvas","#f6f7fa","#17181b"); apply("@rail","#eceef3","#212226");
    apply("@paper","#ffffff","#25262a"); apply("@ink","#1d1d1f","#f5f5f7");
    apply("@muted","#575e69","#b3b7c2"); apply("@line","#dfe2e9","#393b41");
    apply("@fill","#eef0f5","#33353a"); apply("@hover","#e4e8ef","#3a3d44");
    apply("@selection","#dceaff","#1c395a"); apply("@edge","#818999","#828994");
    apply("@action","#0062cc","#0068d6"); apply("@blue","#005bbc","#84bfff");
    apply("@red","#ae2723","#ff9c9a");
    return sheet;
}

inline QLabel *text(const QString &value, const char *role = nullptr) {
    auto *label = new QLabel(value);
    if (role) label->setObjectName(role);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

inline QFrame *card() {
    auto *frame = new QFrame;
    frame->setObjectName("card");
    return frame;
}

class Metric final : public QFrame {
    QLabel *m_value;
    QLabel *m_detail;
public:
    Metric(const QString &title, const QString &detail, const QColor &tone = Primary) {
        setObjectName("card");
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(18, 15, 18, 14);
        layout->setSpacing(6);
        auto *titleLabel = text(title, "muted");
        Q_UNUSED(tone)
        titleLabel->setWordWrap(true);
        layout->addWidget(titleLabel);
        m_value = text("—", "metric");
        layout->addWidget(m_value);
        m_detail = text(detail, "small");
        m_detail->setWordWrap(true);
        layout->addWidget(m_detail);
        setMinimumHeight(110);
    }
    void set(const QString &value, const QString &detail = {}) {
        m_value->setText(value);
        if (!detail.isEmpty()) m_detail->setText(detail);
    }
};

class Trend final : public QWidget {
public:
    struct Sample { double time = 0; double value = std::numeric_limits<double>::quiet_NaN(); };
private:
    QVector<Sample> m_samples;
    QColor m_color;
    QString m_unit;
public:
    explicit Trend(const QColor &color = Primary, const QString &unit = "Mbps") : m_color(color), m_unit(unit) {
        setMinimumHeight(170);
    }
    void clear() { m_samples.clear(); update(); }
    void append(double time, double value) {
        m_samples.append({time, value});
        while (m_samples.size() > 300) m_samples.removeFirst();
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF plot = rect().adjusted(16, 20, -18, -30);
        painter.setPen(QPen(tone("#e0e3e9","#434750"), 1));
        for (int i = 0; i < 4; ++i) {
            const double y = plot.top() + plot.height() * i / 3;
            painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        }
        double maximum = 1;
        int valid = 0;
        for (const auto &sample : m_samples) {
            if (std::isfinite(sample.value)) {
                maximum = qMax(maximum, sample.value * 1.15);
                ++valid;
            }
        }
        if (!valid) {
            painter.setPen(muted());
            painter.drawText(plot, Qt::AlignCenter, "连接后显示趋势");
            return;
        }
        QPainterPath path;
        bool started = false;
        const double newest = m_samples.last().time;
        const double oldest = qMax(m_samples.first().time, newest - 300000.0);
        for (const auto &sample : m_samples) {
            if (!std::isfinite(sample.value)) { started = false; continue; }
            const double x = plot.left() + plot.width() * (sample.time - oldest) / qMax(1.0, newest - oldest);
            const double y = plot.bottom() - qMin(1.0, sample.value / maximum) * plot.height();
            if (started) path.lineTo(x, y);
            else { path.moveTo(x, y); started = true; }
        }
        painter.setPen(QPen(m_color, 2.2));
        painter.drawPath(path);
        painter.setPen(muted());
        painter.drawText(16, height() - 7, "最近 5 分钟");
        painter.drawText(width() - 130, height() - 7, QString("%1 %2").arg(maximum, 0, 'f', 1).arg(m_unit));
    }
};

inline QPushButton *button(const QString &text, const char *role = nullptr) {
    auto *button = new QPushButton(text);
    if (role) button->setObjectName(role);
    button->setMinimumHeight(36);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

inline QString bytes(qint64 value) {
    if (value < 1024) return QString("%1 B").arg(value);
    if (value < 1024 * 1024) return QString("%1 KiB").arg(value / 1024.0, 0, 'f', 1);
    return QString("%1 MiB").arg(value / 1048576.0, 0, 'f', 2);
}
}
