#include "Design.h"
#include <QApplication>
#include <QDateTime>
#include <QDialog>
#include <QFileDialog>
#include <QGraphicsDropShadowEffect>
#include <QHeaderView>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <cmath>

namespace talk {
void Dropdown::paintEvent(QPaintEvent* event) {
    QComboBox::paintEvent(event);
    QPainter painter(this);
    static const auto chevron=symbol("down","#73819a",16);
    chevron.paint(&painter,QRect(width()-25,(height()-16)/2,16,16));
}
static QPixmap renderSvg(QByteArray svg, int size, qreal scale = 2) {
    QPixmap image(QSize(size,size)*scale);
    image.fill(Qt::transparent);
    QSvgRenderer renderer(svg);
    QPainter painter(&image);
    renderer.render(&painter);
    painter.end();
    image.setDevicePixelRatio(scale);
    return image;
}

QIcon brand() {
    static const QByteArray svg = R"xml(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 48 48">
    <defs><linearGradient id="g" x1="0" x2="1" y1="0" y2="1"><stop stop-color="#857bff"/><stop offset="1" stop-color="#4234da"/></linearGradient></defs>
    <path fill="url(#g)" d="M2 16Q2 2 16 2H32Q46 2 46 16V29Q46 42 32 42H20L10 47Q8 48 8 45V39Q2 36 2 29Z"/>
    <path stroke="white" stroke-width="3.3" stroke-linecap="round" d="M12 21v3m6-8v12m6-18v24m6-18v12m6-8v3"/>
    </svg>)xml";
    static QIcon icon = [] {
        QIcon v;
        for (int n : {16,20,24,32,40,48,64,128,256}) v.addPixmap(renderSvg(svg,n,1));
        return v;
    }();
    return icon;
}
QIcon symbol(const QString& name, const QString& color, int size) {
    static const QHash<QString,QString> paths = {
        {"phone","M6 3H4a2 2 0 0 0-2 2c.4 9 8 16.7 17 17a2 2 0 0 0 2-2v-3q0-1-1-1.4l-4-1.4q-1-.4-1.6.3L13 16Q9.5 14.6 7.6 11L9 9.5q.8-.6.4-1.6L8 4Q7.6 3 6 3Z"},
        {"video","M5 5h9q2 0 2 2v10q0 2-2 2H5q-2 0-2-2V7q0-2 2-2Zm11 5 5.5-3v10L16 14"},
        {"noVideo","M4 5Q2 5 2 7v10q0 2 2 2h11q1 0 1-1M9 5h5q2 0 2 2v3l5-3v10m-18-14 18 18"},
        {"history","M3 11a9 9 0 1 1 2.4 7.1M3 5.5V11h5M12 7v5l3 2"},
        {"contacts","M15 21v-1a5 5 0 0 0-5-5H7a5 5 0 0 0-5 5v1M8.5 3a4 4 0 1 0 0 8 4 4 0 1 0 0-8M16 4a3.7 3.7 0 0 1 0 7m2 4q4 1 4 6"},
        {"book","M7 3h12q1 0 1 2v14q0 2-1 2H7q-2 0-2-2V5q0-2 2-2ZM3 8h3m-3 8h3m6.5-9a2 2 0 1 0 .01 0M9 17c0-5 7-5 7 0"},
        {"signal","M2 6h16m-4-4 4 4-4 4M22 18H6m4-4-4 4 4 4"},
        {"pulse","M2 12h5l3-9 4 18 3-9h5"},
        {"gear","M9.6 3 10 1.8h4L14.8 5l2.1 1.2 3.1-.9 2 3.5-2.4 2.2v2.3l2.3 2-2.1 3.6-2.9-.9-2.1 1.3-.8 3H10l-.8-3L7 18l-3 .9-2-3.5 2.4-2.2v-2.4L2 8.8l2-3.5 3 .9L9 5Z M12 8.5a3.5 3.5 0 1 0 .01 0"},
        {"mic","M9 5a3 3 0 0 1 6 0v6a3 3 0 0 1-6 0V5ZM5 10v1a7 7 0 0 0 14 0v-1M12 18v4m-3 0h6"},
        {"mute","M9 9v2a3 3 0 0 0 5 2M9 4q3-5 6 0v6m-10 0v1a7 7 0 0 0 12 5m2-3v-3M12 18v4m-3 0h6M2 2l20 20"},
        {"hang","M2 14q-.5-1.8 1-3c5-4 13-4 18 0q1.5 1.2 1 3l-1 2q-.4 1-1.8.6l-3.4-1q-1-.3-1-1.5v-1.9a14 14 0 0 0-5.6 0v1.9q0 1.2-1 1.5l-3.4 1Q3.4 17 3 16Z"},
        {"lan","M5 3h14q2 0 2 2v10q0 2-2 2H5q-2 0-2-2V5q0-2 2-2Zm7 14v4m-4 0h8"},
        {"headset","M3 15v-3a9 9 0 0 1 18 0v5q0 4-4 4h-4M3 13h4v6H5q-2 0-2-2Zm18 0h-4v6h2"},
        {"copy","M10 8h9a2 2 0 0 1 2 2v9q0 2-2 2h-9q-2 0-2-2v-9q0-2 2-2Zm-7 7V5q0-2 2-2h10"},
        {"add","M12 5v14M5 12h14"},
        {"save","M3 19v-1a5 5 0 0 1 5-5h3q5 0 5 6M9 3a3.5 3.5 0 1 0 .01 0M19 6v6m-3-3h6"},
        {"edit","m4 16 12-12q1.5-1.5 3 0l1 1q1.5 1.5 0 3L8 20l-5 1Zm10-10 4 4"},
        {"delete","M3 6h18M9 6V3h6v3M5 6l1 14q0 1 2 1h8q2 0 2-1l1-14M10 10v7m4-7v7"},
        {"right","m9 6 6 6-6 6"},
        {"down","m6 9 6 6 6-6"},
        {"in","M19 5 5 19M5 8v11h11"},
        {"out","M5 19 19 5M8 5h11v11"},
        {"download","M12 3v12m-5-5 5 5 5-5M4 15v4q0 2 2 2h12q2 0 2-2v-4"},
        {"search","M10 3a7 7 0 1 0 .01 0M15 15l6 6"},
        {"x","M6 6l12 12M18 6 6 18"},
        {"refresh","M21 5v6h-6m6 0a9 9 0 1 0-2 7"},
        {"check","M4 12l5 5L20 6"},
        {"info","M12 2a10 10 0 1 0 .01 0M12 11v6M12 7v.2"},
        {"wifi","M2 8q10-8 20 0M5 12q7-6 14 0M8 16q4-4 8 0M12 20v-.1"},
        {"more","M5 12v.2m7-.2v.2m7-.2v.2"},
        {"folder","M3 6a2 2 0 0 1 2-2h5l3 3h6q2 0 2 2v9q0 2-2 2H5q-2 0-2-2V6Z"}
    };
    if (name.isEmpty()) return {};
    auto svg = QString("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path d='%1' "
                       "fill='none' stroke='%2' stroke-width='1.85' stroke-linecap='round' "
                       "stroke-linejoin='round'/></svg>").arg(paths.value(name), color);
    return QIcon(renderSvg(svg.toUtf8(),size));
}

QVBoxLayout* column(QWidget* w,int pad,int gap) {
    auto* box = new QVBoxLayout(w);
    box->setContentsMargins(pad,pad,pad,pad);
    box->setSpacing(gap);
    return box;
}
QHBoxLayout* row(QWidget* w,int gap) {
    auto* box = new QHBoxLayout(w);
    box->setContentsMargins(0,0,0,0);
    box->setSpacing(gap);
    return box;
}
QLabel* label(const QString& text,const QString& kind) {
    auto* l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setProperty("kind",kind);
    return l;
}
QLabel* glyph(const QString& icon,const QString& color,int size) {
    auto* l = label();
    l->setPixmap(symbol(icon,color,size).pixmap(QSize(size,size),2.0));
    l->setFixedSize(size,size);
    l->setAlignment(Qt::AlignCenter);
    return l;
}
QPushButton* button(const QString& text,const QString& icon,const QString& kind,const QString& id) {
    auto* b = new QPushButton(text);
    b->setProperty("kind",kind);
    b->setObjectName(id);
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoDefault(false);
    b->setMinimumHeight(38);
    if (!icon.isEmpty()) {
        auto color = (kind=="primary" || kind=="danger" || kind=="answer" || kind=="glass")
            ? "#ffffff" : (kind=="soft" || kind=="link" ? "#5346db" : "#53627c");
        b->setIcon(symbol(icon,color));
        b->setIconSize({18,18});
        if (!text.isEmpty()) b->setText(" " + text);
    }
    b->setAccessibleName(text);
    return b;
}
QPushButton* tool(const QString& icon,const QString& tip,const QString& id) {
    auto* b = button({},icon,"tool",id);
    b->setFixedSize(34,34);
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    return b;
}
QLineEdit* field(const QString& placeholder,const QString& id) {
    auto* f = new QLineEdit;
    f->setObjectName(id);
    f->setAccessibleName(placeholder);
    f->setPlaceholderText(placeholder);
    f->setClearButtonEnabled(true);
    f->setMinimumHeight(40);
    f->setMaxLength(160);
    return f;
}
QFrame* card() {
    auto* panel = new QFrame;
    panel->setProperty("kind","card");
    return panel;
}
QFrame* rule() {
    auto* r = new QFrame;
    r->setFixedHeight(1);
    r->setStyleSheet("background:#e9ebf3;border:none;");
    return r;
}
QWidget* emptyState(const QString& icon, const QString& title, const QString& detail) {
    auto* w = new QWidget;
    auto* layout = column(w,6,6);
    layout->addStretch();
    auto* badge = glyph(icon,"#796eea",24);
    badge->setFixedSize(46,46);
    badge->setStyleSheet("border-radius:23px;background:#f1f0ff;");
    layout->addWidget(badge,0,Qt::AlignHCenter);
    layout->addWidget(label(title,"bold"),0,Qt::AlignHCenter);
    if (!detail.isEmpty()) layout->addWidget(label(detail,"muted"),0,Qt::AlignHCenter);
    layout->addStretch();
    return w;
}
QTableWidget* table(const QStringList& columns, const QString& id) {
    auto* t = new QTableWidget(0,columns.size());
    t->setObjectName(id);
    t->setHorizontalHeaderLabels(columns);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setShowGrid(false);
    t->setWordWrap(false);
    t->verticalHeader()->hide();
    t->verticalHeader()->setDefaultSectionSize(44);
    t->horizontalHeader()->setFixedHeight(36);
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    t->horizontalHeader()->setStretchLastSection(true);
    t->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    t->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    t->setFocusPolicy(Qt::StrongFocus);
    return t;
}
QTableWidgetItem* cell(QString text,const QString& color,bool mono) {
    auto* c = new QTableWidgetItem(text);
    c->setToolTip(text.toHtmlEscaped());
    if (!color.isEmpty()) c->setForeground(QColor(color));
    if (mono) { QFont font("Consolas"); font.setPixelSize(14); c->setFont(font); }
    return c;
}
QString chooseExport(QWidget* owner,const QString& name) {
    return QFileDialog::getSaveFileName(owner, "导出 CSV",
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/" + name
        + QDateTime::currentDateTime().toString("-yyyyMMdd-HHmmss.csv"),"CSV (*.csv)");
}
bool confirm(QWidget* owner,const QString& title,const QString& detail,const QString& action) {
    QDialog d(owner);
    d.setWindowTitle(title);
    auto* col = column(&d,24,20);
    auto* note = label(detail);
    note->setWordWrap(true);
    note->setMinimumWidth(310);
    col->addWidget(note);
    auto* line = row();
    auto* no = button("取消");
    auto* yes = button(action,{},"danger","confirmAction");
    line->addStretch(); line->addWidget(no); line->addWidget(yes);
    col->addLayout(line);
    QObject::connect(no,&QPushButton::clicked,&d,&QDialog::reject);
    QObject::connect(yes,&QPushButton::clicked,&d,&QDialog::accept);
    return d.exec() == QDialog::Accepted;
}
void clearLayout(QLayout* layout) {
    while (auto* child = layout->takeAt(0)) {
        if (child->widget()) { child->widget()->hide(); child->widget()->deleteLater(); }
        else if (child->layout()) clearLayout(child->layout());
        delete child;
    }
}

Banner::Banner(QWidget* parent) : QFrame(parent) { setFixedHeight(126); }
void Banner::paintEvent(QPaintEvent*) {
    QPainter g(this);
    g.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(rect(),16,16);
    g.setClipPath(shape);
    QLinearGradient sky(0,height(),width(),0);
    sky.setColorAt(0,QColor("#4238c9"));
    sky.setColorAt(.56,QColor("#6255e5"));
    sky.setColorAt(1,QColor("#897bfc"));
    g.fillPath(shape,sky);
    const double w = width(), h = height();
    for (int l = 0; l < 42; ++l) {
        double t = l / 41.;
        QPainterPath line;
        line.moveTo(w*.27, h*1.28);
        line.cubicTo(w*.49,h*(1.14 - .92*t),w*.46,h*(.2 + .94*t),w*.65,h*(.75 - .31*t));
        line.cubicTo(w*.79,h*(1.08 - 1.68*t),w*.88,h*(-.53 + 2.08*t),w*1.08,h*(.29 + .25*t));
        QColor c(212,232,255, int(33+65*t));
        g.setPen(QPen(c,.85));
        g.drawPath(line);
    }
}
} // namespace talk
