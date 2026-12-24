// (c) 2026 Glowing Cat Software
#pragma once
// A small clickable color swatch (the Java dialog's 60x24 JPanel with a dark-gray border). A click
// opens a QColorDialog; the choice is kept only when the user accepts it.
#include <QColor>
#include <QPushButton>
#include <functional>

namespace aichat::ui {

class ColorSwatchButton : public QPushButton {
    Q_OBJECT
public:
    /// (initial color, parent, dialog title) -> chosen color, or an invalid QColor if cancelled.
    using Picker = std::function<QColor(const QColor &, QWidget *, const QString &)>;

    explicit ColorSwatchButton(const QColor &color, const QString &dialogTitle, QWidget *parent = nullptr);

    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    /// "#RRGGBB" (upper case), the format Preferences stores.
    QString hex() const;
    /// Opens the picker as a click does.
    void choose();

    /// Replaces QColorDialog::getColor (tests). Pass an empty function to restore the default.
    static void setPicker(Picker picker);

signals:
    void colorChanged(const QColor &color);

private:
    QColor m_color;
    QString m_title;
};

}  // namespace aichat::ui
