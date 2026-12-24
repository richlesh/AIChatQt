// (c) 2026 Glowing Cat Software
#include "aichat/ui/ColorSwatchButton.h"

#include <QColorDialog>

namespace aichat::ui {

namespace {
ColorSwatchButton::Picker &picker() {
    static ColorSwatchButton::Picker p;
    return p;
}
}  // namespace

ColorSwatchButton::ColorSwatchButton(const QColor &color, const QString &dialogTitle, QWidget *parent)
    : QPushButton(parent), m_color(color), m_title(dialogTitle) {
    setFixedSize(60, 24);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAutoDefault(false);
    setToolTip(dialogTitle);
    setColor(color);
    connect(this, &QPushButton::clicked, this, [this]() { choose(); });
}

void ColorSwatchButton::setColor(const QColor &color) {
    m_color = color;
    setStyleSheet(QStringLiteral("QPushButton { background-color: %1; border: 1px solid #404040; }")
                      .arg(m_color.name()));
}

QString ColorSwatchButton::hex() const { return m_color.name().toUpper(); }

void ColorSwatchButton::choose() {
    QColor c;
    if (picker()) c = picker()(m_color, window(), m_title);
    else c = QColorDialog::getColor(m_color, window(), m_title);
    if (!c.isValid()) return;
    setColor(c);
    emit colorChanged(c);
}

void ColorSwatchButton::setPicker(Picker p) { picker() = std::move(p); }

}  // namespace aichat::ui
