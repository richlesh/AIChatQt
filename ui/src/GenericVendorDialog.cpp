// (c) 2026 Glowing Cat Software
#include "aichat/ui/GenericVendorDialog.h"

#include "aichat/GenericVendorConfig.h"
#include "aichat/ui/UiStrings.h"

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace aichat::ui {

GenericVendorDialog::GenericVendorDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle(strings::genericTitle());
    setObjectName(QStringLiteral("aichat.genericDialog"));
    setModal(true);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    auto *header = new QLabel(strings::genericHeader());
    header->setTextFormat(Qt::RichText);
    layout->addWidget(header);

    m_edit = new QPlainTextEdit;
    m_edit->setObjectName(QStringLiteral("aichat.genericYaml"));
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSize(13);
    m_edit->setFont(mono);
    m_edit->setTabStopDistance(2 * QFontMetricsF(mono).horizontalAdvance(QLatin1Char(' ')));
    m_edit->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_edit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    m_edit->setPlainText(GenericVendorConfig::loadYamlString());
    layout->addWidget(m_edit, 1);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    buttons->addStretch(1);
    auto *defaultsBtn = new QPushButton(strings::genericReset());
    defaultsBtn->setObjectName(QStringLiteral("aichat.genericReset"));
    defaultsBtn->setAutoDefault(false);
    auto *okBtn = new QPushButton(strings::genericOk());
    okBtn->setObjectName(QStringLiteral("aichat.genericOk"));
    okBtn->setDefault(true);
    auto *cancelBtn = new QPushButton(strings::genericCancel());
    cancelBtn->setObjectName(QStringLiteral("aichat.genericCancel"));
    cancelBtn->setAutoDefault(false);
    buttons->addWidget(defaultsBtn);
    buttons->addSpacing(20);
    buttons->addWidget(okBtn);
    buttons->addWidget(cancelBtn);
    layout->addLayout(buttons);

    connect(defaultsBtn, &QPushButton::clicked, this, [this]() { confirmAndReset(); });
    connect(okBtn, &QPushButton::clicked, this, [this]() { accept(); });
    connect(cancelBtn, &QPushButton::clicked, this, [this]() { reject(); });

    setMinimumSize(500, 400);
    resize(800, 640);
}

QString GenericVendorDialog::yamlText() const { return m_edit->toPlainText(); }

void GenericVendorDialog::setYamlText(const QString &yaml) { m_edit->setPlainText(yaml); }

void GenericVendorDialog::resetToDefaults() { m_edit->setPlainText(GenericVendorConfig::defaultYaml()); }

void GenericVendorDialog::confirmAndReset() {
    const auto choice = QMessageBox::question(this, strings::genericResetTitle(), strings::genericResetQuestion(),
                                              QMessageBox::Yes | QMessageBox::No);
    if (choice == QMessageBox::Yes) resetToDefaults();
}

void GenericVendorDialog::accept() {
    m_confirmed = true;
    if (!GenericVendorConfig::saveYamlString(m_edit->toPlainText())) {
        QMessageBox::warning(this, strings::genericTitle(), strings::genericSaveFailed());
    }
    QDialog::accept();
}

}  // namespace aichat::ui
