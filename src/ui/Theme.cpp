#include "Design.h"
#include <QApplication>
#include <QStyleFactory>
namespace talk {
void installTheme() {
    qApp->setStyle(QStyleFactory::create("Fusion"));
    QFont font("Microsoft YaHei UI");
    font.setPixelSize(14);
    qApp->setFont(font);
    qApp->setWindowIcon(brand());
    QPalette pal;
    pal.setColor(QPalette::Window, QColor("#f6f7fb"));
    pal.setColor(QPalette::Base, Qt::white);
    pal.setColor(QPalette::Text, QColor("#18233d"));
    pal.setColor(QPalette::ButtonText, QColor("#18233d"));
    pal.setColor(QPalette::PlaceholderText, QColor("#919cb1"));
    pal.setColor(QPalette::WindowText, QColor("#18233d"));
    pal.setColor(QPalette::Highlight, QColor("#6558e8"));
    pal.setColor(QPalette::HighlightedText, Qt::white);
    qApp->setPalette(pal);
    qApp->setStyleSheet(R"qss(
QDialog, QFrame#rail { background:white; }
QFrame#rail { border-right:1px solid #e4e8f1; }
QFrame[kind="card"] { background:white; border:1px solid #e3e7f0; border-radius:16px; }
QFrame#surface { background:#11172c; border-radius:15px; }
QLabel { background:transparent; border:none; color:#17213c; }
QLabel[kind="brand"] {font: bold 21px "Segoe UI"; color:#202a47;}
QLabel[kind="page"] {font-size:25px; font-weight:700;}
QLabel[kind="heading"] {font-size:17px; font-weight:600;}
QLabel[kind="bold"] {font-weight:600;}
QLabel[kind="small"] {font-size:12px;color:#78849e;}
QLabel[kind="muted"] {font-size:13px;color:#71809a;}
QLabel[kind="eyebrow"] {font-size:12px;color:#909bb0;font-weight:600;}
QLabel[kind="hint"] {font-size:13px;color:#5147bc;background:#eeedff;border-radius:8px;padding:8px 12px;}
QLabel[kind="issue"] {color:#b53345;font-size:13px;}
QLabel[kind="bright"] {color:white;font-size:18px;font-weight:600;}
QLabel[kind="address"] {color:white;font: bold 25px "Consolas";}
QLabel[kind="bannerTitle"] {color:#efedff;font-size:13px;}
QLabel[kind="number"] {font: bold 24px "Segoe UI";color:#202944;}
QLabel[kind="mono"] {font: 14px "Consolas";color:#606d89;}
QLabel[kind="time"] {font: bold 28px "Consolas";color:#5650d6;}
QPushButton {background:white; color:#37445f; border:1px solid #dce1ed;
             border-radius:9px; padding:0 15px;font-size:14px;font-weight:500;}
QPushButton:hover {color:#4d43c6;border-color:#bdb8f6;background:#f8f8ff;}
QPushButton:pressed {background:#eaeafa;}
QPushButton:focus {border-color:#8b85ef;}
QPushButton[kind="primary"] {background:#5b50e1;border:1px solid #5b50e1;color:white;font-weight:600;}
QPushButton[kind="primary"]:hover {background:#4c41d3;}
QPushButton[kind="primary"]:pressed {background:#3c32ba;}
QPushButton[kind="soft"] {background:#efeeff;color:#5145d4;border:1px solid #eeecff;font-weight:600;}
QPushButton[kind="soft"]:hover {background:#e1defe;}
QPushButton[kind="answer"] {background:#079875;border:0;color:white;font-weight:600;}
QPushButton[kind="answer"]:hover {background:#078566;}
QPushButton[kind="danger"] {background:#df4455;border:0;color:white;font-weight:600;}
QPushButton[kind="danger"]:hover {background:#ca3545;}
QPushButton[kind="glass"] {background:rgba(255,255,255,32);color:white;border:1px solid rgba(255,255,255,72);padding:0 8px;}
QPushButton[kind="glass"]:hover {background:rgba(255,255,255,70);}
QPushButton[kind="link"] {color:#584ed5;background:transparent;border:none;padding:0 6px;font-size:13px;}
QPushButton[kind="link"]:hover {background:#f1f0ff;}
QPushButton[kind="tool"] {background:transparent;border:none;padding:0;}
QPushButton[kind="tool"]:hover, QPushButton[kind="tool"]:focus {background:#edefff;}
QPushButton[kind="nav"] {background:transparent;color:#586780; text-align:left;
    border:1px solid transparent; border-radius:10px; font-size:15px; padding:0 16px;}
QPushButton[kind="nav"]:hover {background:#f5f6fa;}
QPushButton[kind="nav"]:checked {background:#eeedff;color:#4e41d4;font-weight:600;}
QPushButton[kind="nav"]:focus {border-color:#d9d5ff;}
QPushButton:disabled,QPushButton[kind="primary"]:disabled,QPushButton[kind="soft"]:disabled,
QPushButton[kind="danger"]:disabled,QPushButton[kind="answer"]:disabled {color:#98a1b4;background:#edf0f6;border-color:#edf0f6;}
QPushButton[kind="tool"]:disabled, QPushButton[kind="link"]:disabled {background:transparent;color:#99a1b3;}
QLineEdit,QSpinBox,QComboBox {background:white;border:1px solid #d8deeb;border-radius:9px;padding:0 11px; color:#1b2844;}
QLineEdit:hover,QSpinBox:hover,QComboBox:hover {border-color:#b4bcd6;}
QLineEdit:focus,QSpinBox:focus,QComboBox:focus {border:1px solid #7569eb;}
QLineEdit:disabled,QComboBox:disabled,QSpinBox:disabled {color:#949fb2;background:#f6f7fb;}
QLineEdit#destination {font:17px "Consolas";padding:0 12px;}
QComboBox {padding-right:18px;}
QComboBox::drop-down {width:24px;border:0;}
QComboBox QAbstractItemView {background:white;border:1px solid #e0e4ed;selection-background-color:#eeedff;
  selection-color:#4c42c9;outline:none;}
QTableWidget {background:white; border:none;color:#273451;selection-background-color:#f1f0ff;
             selection-color:#38309a;outline:none;font-size:13px;}
QTableWidget::item {padding:0 6px;border:none;border-bottom:1px solid #edf0f6;}
QTableWidget::item:hover {background:#f8f9ff;}
QHeaderView {background:#f6f8fc;border:0;}
QHeaderView::section {background:#f6f8fc;color:#6b7894; font-size:12px;font-weight:600;
                        border:0;padding-left:8px;}
QScrollArea {border:0;background:transparent;}
QScrollBar:vertical {width:9px;margin:0;border:none;background:transparent;}
QScrollBar:horizontal {height:9px;margin:0;border:none;background:transparent;}
QScrollBar::handle {background:#ced5e5;border-radius:4px; min-height:28px;min-width:28px;}
QScrollBar::handle:hover {background:#aeb7d2;}
QScrollBar::add-line,QScrollBar::sub-line {height:0;width:0;border:none;}
QScrollBar::add-page,QScrollBar::sub-page {background:none;}
QToolTip {background:#222b46;color:white;padding:5px 8px;border:0;}
QMenu {background:white;border:1px solid #e0e3ed;padding:5px;}
QMenu::item {padding:8px 18px;}
QMenu::item:selected {background:#efeeff;color:#4d40c9;}
)qss");
}
} // namespace talk
