#pragma once

#include <coreplugin/ioutputpane.h>

#include <QProcess>
#include <QPointer>

QT_BEGIN_NAMESPACE
class QTextBrowser;
class QPlainTextEdit;
class QToolButton;
QT_END_NAMESPACE

namespace ClaudeCode::Internal {

class ClaudeOutputPane : public Core::IOutputPane
{
    Q_OBJECT

public:
    explicit ClaudeOutputPane(QObject *parent = nullptr);
    ~ClaudeOutputPane() override;

    // IOutputPane interface
    QWidget *outputWidget(QWidget *parent) override;
    QList<QWidget *> toolBarWidgets() const override;
    void clearContents() override;
    void setFocus() override;
    bool hasFocus() const override;
    bool canFocus() const override;
    bool canNavigate() const override;
    bool canNext() const override;
    bool canPrevious() const override;
    void goToNext() override;
    void goToPrev() override;

    void sendMessage(const QString &message);
    void sendCodeWithMessage(const QString &code, const QString &filePath,
                             const QString &message);
    void startNewChat();

private:
    void setupUi(QWidget *parent);
    void onSendClicked();
    void onStopClicked();
    void onReadyReadStdout();
    void onReadyReadStderr();
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);
    void appendUserMessage(const QString &text);
    void appendClaudeResponse(const QString &text);
    void appendSystemMessage(const QString &text);
    void runClaude(const QString &prompt);
    QString stripAnsiCodes(const QString &text) const;
    QString workingDirectory() const;
    void setRunning(bool running);
    bool eventFilter(QObject *obj, QEvent *event) override;

    QPointer<QWidget> m_mainWidget;
    QTextBrowser *m_outputView = nullptr;
    QPlainTextEdit *m_inputEdit = nullptr;
    QToolButton *m_sendButton = nullptr;
    QToolButton *m_stopButton = nullptr;
    QToolButton *m_newChatButton = nullptr;
    QProcess *m_process = nullptr;
    bool m_hasPreviousConversation = false;
    QString m_accumulatedOutput;
};

} // namespace ClaudeCode::Internal
