#include "aichat/LLMClient.h"
#include <QtTest>

class SkeletonTest : public QObject {
    Q_OBJECT
private slots:
    void agentMessageFactories() {
        auto m = aichat::AgentMessage::toolResult("c1", "ok");
        QCOMPARE(m.role, QString("tool"));
        QCOMPARE(m.toolCallId, QString("c1"));
        QVERIFY(!aichat::AgentReply{}.hasToolCalls());
    }
};

QTEST_APPLESS_MAIN(SkeletonTest)
#include "test_skeleton.moc"
