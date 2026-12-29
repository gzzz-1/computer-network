#pragma once
#include <QLabel>
#include <QBoxLayout>
#include <QPushButton>
#include <QLineEdit>
#include <QIcon>
#include <QFrame>
#include <QTableWidget>
#include <QComboBox>
#include <QStackedWidget>

namespace talk {
class Dropdown final : public QComboBox {
protected:
    void paintEvent(QPaintEvent*) override;
};
void installTheme();
QIcon symbol(const QString& name, const QString& color = "#68738d", int size = 20);
QIcon brand();
QLabel* label(const QString& text = {}, const QString& kind = {});
QLabel* glyph(const QString& icon, const QString& color = "#68738d", int size = 18);
QPushButton* button(const QString& text, const QString& icon = {}, const QString& kind = "base",
                    const QString& id = {});
QPushButton* tool(const QString& icon, const QString& tip, const QString& id = {});
QLineEdit* field(const QString& placeholder, const QString& id);
QFrame* card();
QFrame* rule();
QWidget* emptyState(const QString& icon, const QString& title, const QString& detail);
QVBoxLayout* column(QWidget* w = nullptr, int pad = 0, int gap = 0);
QHBoxLayout* row(QWidget* w = nullptr, int gap = 10);
QTableWidget* table(const QStringList& columns, const QString& id);
QTableWidgetItem* cell(QString text, const QString& color = {}, bool mono = false);
QString chooseExport(QWidget* owner, const QString& filename);
bool confirm(QWidget* owner, const QString& title, const QString& detail, const QString& action = "删除");
void clearLayout(QLayout* layout);

class Banner : public QFrame {
public:
    explicit Banner(QWidget* parent = nullptr);
protected:
    void paintEvent(QPaintEvent*) override;
};
} // namespace talk
