// (c) 2026 Glowing Cat Software
// aichat-app host behavior (ui/app/AppHost.h): context truncation, selection scope, Improve
// Writing, undo, file handling, dark mode. Offscreen, fallback chat view, fake LLM.
#include "../app/AppHost.h"

#include "aichat/ConfigPaths.h"

#include <QApplication>
#include <QMutex>
#include <QMutexLocker>
#include <QTemporaryDir>
#include <QTest>

using namespace aichat;
using namespace aichat::ui;
using namespace apphost;

namespace {

class RecordingLLM : public LLMClient {
public:
    QString chat(const QList<ChatMessage> &messages, const QString &systemPrompt) override {
        QMutexLocker l(&m);
        lastMessages = messages;
        lastSystem = systemPrompt;
        ++calls;
        return QStringLiteral("ok");
    }
    QString lastUserContent() {
        QMutexLocker l(&m);
        for (int i = lastMessages.size() - 1; i >= 0; --i)
            if (lastMessages.at(i).role == QLatin1String("user")) return lastMessages.at(i).content;
        return {};
    }
    int callCount() {
        QMutexLocker l(&m);
        return calls;
    }
    QString system() {
        QMutexLocker l(&m);
        return lastSystem;
    }
    QMutex m;
    QList<ChatMessage> lastMessages;
    QString lastSystem;
    int calls = 0;
};

QString numbered(int lines) {
    QString s;
    for (int i = 0; i < lines; ++i) s += QStringLiteral("123456789\n");
    return s;
}

}  // namespace

class AppHostTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_home;
    std::unique_ptr<QApplication> m_app;

private slots:
    void initTestCase() {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        qputenv("AICHAT_NO_WEBENGINE", "1");
        QVERIFY(m_home.isValid());
        ConfigPaths::setHomeOverride(m_home.path());
        static int argc = 1;
        static char arg0[] = "test_app_host";
        static char *argv[] = {arg0, nullptr};
        m_app = std::make_unique<QApplication>(argc, argv);
        Q_INIT_RESOURCE(app);
    }

    void shortDocumentIsUnchanged() {
        const QString d = numbered(100);
        bool t = true;
        QCOMPARE(truncateForContext(d, 500, &t), d);
        QVERIFY(!t);
        const QString edge(20000, QLatin1Char('x'));
        QCOMPARE(truncateForContext(edge, 0), edge);
    }

    void longDocumentWindowsAroundCaret() {
        const QString d = numbered(3000);  // 30000 chars
        bool t = false;
        const QString r = truncateForContext(d, 15000, &t);
        QVERIFY(t);
        const QString expected = QStringLiteral("[... 500 lines, 5000 characters omitted from beginning ...]\n") + d.mid(5000, 20000)
                                 + QStringLiteral("\n[... 500 lines, 5000 characters omitted from end ...]");
        QCOMPARE(r, expected);
    }

    void longDocumentAtStartAndEnd() {
        const QString d = numbered(3000);
        const QString atStart = truncateForContext(d, 0);
        QVERIFY(!atStart.startsWith(QLatin1String("[...")));
        QVERIFY(atStart.endsWith(QStringLiteral("\n[... 2000 lines, 20000 characters omitted from end ...]")));
        const QString atEnd = truncateForContext(d, 30000);
        QVERIFY(atEnd.startsWith(QStringLiteral("[... 2000 lines, 20000 characters omitted from beginning ...]\n")));
        QVERIFY(atEnd.endsWith(QLatin1String("123456789\n")));
    }

    void truncationNoticeShownOncePerLongStretch() {
        QPlainTextEdit edit;
        EditorDocument doc(&edit);
        int notices = 0;
        doc.setTruncationNotice([&]() { ++notices; });
        edit.setPlainText(numbered(3000));
        doc.contextText();
        doc.contextText();
        QCOMPARE(notices, 1);
        edit.setPlainText(QStringLiteral("short"));
        doc.contextText();
        edit.setPlainText(numbered(3000));
        doc.contextText();
        QCOMPARE(notices, 2);
    }

    void fullReplacementIsOneUndoStep() {
        QPlainTextEdit edit;
        EditorDocument doc(&edit);
        edit.setPlainText(QStringLiteral("original\ntext"));
        edit.document()->clearUndoRedoStacks();
        doc.setText(QStringLiteral("replaced\nby\nthe AI"));
        QCOMPARE(edit.toPlainText(), QStringLiteral("replaced\nby\nthe AI"));
        QCOMPARE(edit.textCursor().position(), 0);
        edit.undo();
        QCOMPARE(edit.toPlainText(), QStringLiteral("original\ntext"));
        edit.redo();
        QCOMPARE(edit.toPlainText(), QStringLiteral("replaced\nby\nthe AI"));
    }

    void selectionScopeReplacesOnlyTheSelection() {
        QPlainTextEdit edit;
        const QString doc = QStringLiteral("First line.\nTeh quick fox.\nLast line.\n");
        edit.setPlainText(doc);
        edit.document()->clearUndoRedoStacks();
        const QString sel = QStringLiteral("Teh quick fox.\n");
        const int start = int(doc.indexOf(sel));
        int mismatches = 0;
        SelectionScope s(&edit, QStringLiteral("/tmp/d.md"), sel, start, [&]() { ++mismatches; });
        QCOMPARE(s.text(), sel);
        QCOMPARE(s.contextText(), sel);
        QCOMPARE(s.filePath(), QStringLiteral("/tmp/d.md"));
        s.setText(QStringLiteral("The quick fox."));  // trailing newline restored
        QCOMPARE(edit.toPlainText(), QStringLiteral("First line.\nThe quick fox.\nLast line.\n"));
        QCOMPARE(edit.textCursor().selectedText(), QStringLiteral("The quick fox.\n").replace(QLatin1Char('\n'), QChar(0x2029)));
        QCOMPARE(mismatches, 0);
        edit.undo();  // one step
        QCOMPARE(edit.toPlainText(), doc);
    }

    void selectionScopeFindsMovedTextAndRefusesChangedOrAmbiguous() {
        QPlainTextEdit edit;
        const QString doc = QStringLiteral("alpha teh beta");
        edit.setPlainText(doc);
        int mismatches = 0;
        SelectionScope moved(&edit, QString(), QStringLiteral("teh"), 6, [&]() { ++mismatches; });
        edit.setPlainText(QStringLiteral("NEW alpha teh beta"));
        moved.setText(QStringLiteral("the"));
        QCOMPARE(edit.toPlainText(), QStringLiteral("NEW alpha the beta"));
        QCOMPARE(mismatches, 0);

        edit.setPlainText(QStringLiteral("alpha the beta"));
        SelectionScope changed(&edit, QString(), QStringLiteral("teh"), 6, [&]() { ++mismatches; });
        changed.setText(QStringLiteral("x"));
        QCOMPARE(edit.toPlainText(), QStringLiteral("alpha the beta"));
        QCOMPARE(mismatches, 1);

        edit.setPlainText(QStringLiteral("teh and teh"));
        SelectionScope twice(&edit, QString(), QStringLiteral("teh"), 99, [&]() { ++mismatches; });
        twice.setText(QStringLiteral("x"));
        QCOMPARE(edit.toPlainText(), QStringLiteral("teh and teh"));
        QCOMPARE(mismatches, 2);
    }

    void keepEnding() {
        QCOMPARE(SelectionScope::keepEnding(QStringLiteral("old\n"), QStringLiteral("fixed")), QStringLiteral("fixed\n"));
        QCOMPARE(SelectionScope::keepEnding(QStringLiteral("old"), QStringLiteral("fixed\n\n")), QStringLiteral("fixed"));
        QCOMPARE(SelectionScope::keepEnding(QStringLiteral("old\n"), QStringLiteral("fixed\n")), QStringLiteral("fixed\n"));
    }

    void improveWritingSendsSelectionOnly() {
        auto llm = std::make_shared<RecordingLLM>();
        AppWindow w(llm, std::make_shared<Preferences>(Preferences::load()));
        QVERIFY(!w.panel()->usesWebView());
        QCOMPARE(w.improveAction()->shortcut(), QKeySequence(Qt::ALT | Qt::CTRL | Qt::Key_I));
        QCOMPARE(w.improveAction()->text(), QStringLiteral("Improve Writing (AI)"));
        const QString doc = QStringLiteral("Intro paragraph.\n\nTeh quick fox jumps.\n\nOutro paragraph.\n");
        w.editor()->setPlainText(doc);
        QTextCursor c(w.editor()->document());
        const int s = int(doc.indexOf(QStringLiteral("Teh")));
        c.setPosition(s);
        c.setPosition(s + 19, QTextCursor::KeepAnchor);  // "Teh quick fox jumps"
        w.editor()->setTextCursor(c);
        QCOMPARE(c.selectedText(), QStringLiteral("Teh quick fox jumps"));

        w.improveWriting();
        QTRY_VERIFY_WITH_TIMEOUT(llm->callCount() == 1, 20000);
        const QString sent = llm->lastUserContent();
        QVERIFY2(sent.contains(improveWritingSelection()), qPrintable(sent));
        QVERIFY(sent.contains(QStringLiteral("```markdown\nTeh quick fox jumps\n```")));
        QVERIFY(!sent.contains(QStringLiteral("Intro paragraph")));
        QVERIFY(!sent.contains(QStringLiteral("Outro paragraph")));
        QVERIFY(sent.contains(QStringLiteral("Word count:\n```\n")));
        QVERIFY(llm->system().contains(QStringLiteral("AIChat Demo")));
        QTRY_VERIFY_WITH_TIMEOUT(!w.panel()->session()->isBusy(), 20000);
    }

    void improveWritingWithoutSelectionSendsWholeDocument() {
        auto llm = std::make_shared<RecordingLLM>();
        AppWindow w(llm, std::make_shared<Preferences>(Preferences::load()));
        const QString doc = QStringLiteral("Intro paragraph.\n\nOutro paragraph.\n");
        w.editor()->setPlainText(doc);
        w.improveWriting();
        QTRY_VERIFY_WITH_TIMEOUT(llm->callCount() == 1, 20000);
        const QString sent = llm->lastUserContent();
        QVERIFY(sent.contains(improveWritingDocument()));
        QVERIFY(sent.contains(QStringLiteral("```markdown\n") + doc + QStringLiteral("\n```")));
        QTRY_VERIFY_WITH_TIMEOUT(!w.panel()->session()->isBusy(), 20000);
    }

    void fileHandlingAndDirtyTitle() {
        auto llm = std::make_shared<RecordingLLM>();
        AppWindow w(llm, std::make_shared<Preferences>(Preferences::load()));
        QCOMPARE(w.windowTitle(), QStringLiteral("Untitled[*] - AIChat Demo"));
        QVERIFY(!w.isDirty());
        w.editor()->insertPlainText(QStringLiteral("typed"));  // like typing; setPlainText resets the flag
        QVERIFY(w.isDirty());
        QVERIFY(w.isWindowModified());

        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("note.md"));
        QVERIFY(w.saveTo(path));
        QVERIFY(!w.isDirty());
        QCOMPARE(w.windowTitle(), QStringLiteral("note.md[*] - AIChat Demo"));
        QCOMPARE(w.document().filePath(), path);

        w.editor()->insertPlainText(QStringLiteral("!"));
        QVERIFY(w.isDirty());
        w.setAskSave([]() { return QMessageBox::Cancel; });
        QVERIFY(!w.newDocument());
        QCOMPARE(w.editor()->toPlainText(), QStringLiteral("typed!"));
        w.setAskSave([]() { return QMessageBox::Discard; });
        QVERIFY(w.newDocument());
        QVERIFY(w.editor()->toPlainText().isEmpty());
        QVERIFY(w.document().filePath().isEmpty());

        QVERIFY(w.openFile(path));
        QCOMPARE(w.editor()->toPlainText(), QStringLiteral("typed"));
        QVERIFY(!w.isDirty());
    }

    void darkModeToggle() {
        auto llm = std::make_shared<RecordingLLM>();
        AppWindow w(llm, std::make_shared<Preferences>(Preferences::load()));
        QVERIFY(!w.darkModeAction()->isChecked());
        w.darkModeAction()->setChecked(true);
        QVERIFY(w.editor()->styleSheet().contains(QStringLiteral("#1e1e1e")));
        w.darkModeAction()->setChecked(false);
        QVERIFY(w.editor()->styleSheet().isEmpty());
    }
};

QTEST_APPLESS_MAIN(AppHostTest)
#include "test_app_host.moc"
