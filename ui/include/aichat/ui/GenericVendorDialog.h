// (c) 2026 Glowing Cat Software
#pragma once
// Port of GenericVendorDialog.java: edits the YAML of the "Generic" vendor (generic.yml).
// Like Java, OK saves the text as it is (no YAML validation) and Cancel discards it.
#include <QDialog>

class QPlainTextEdit;

namespace aichat::ui {

class GenericVendorDialog : public QDialog {
    Q_OBJECT
public:
    explicit GenericVendorDialog(QWidget *parent = nullptr);

    QString yamlText() const;
    void setYamlText(const QString &yaml);
    /// True once OK was pressed (Java isConfirmed()).
    bool isConfirmed() const { return m_confirmed; }

public slots:
    /// Loads GenericVendorConfig::defaultYaml() into the editor (no confirmation).
    void resetToDefaults();
    /// Saves the text with GenericVendorConfig::saveYamlString and closes with Accepted.
    void accept() override;

private:
    void confirmAndReset();

    QPlainTextEdit *m_edit;
    bool m_confirmed = false;
};

}  // namespace aichat::ui
