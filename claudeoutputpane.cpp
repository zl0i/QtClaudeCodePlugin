#include "claudeoutputpane.h"
#include "claudecodeconstants.h"
#include "claudecodetr.h"

#include <projectexplorer/project.h>
#include <projectexplorer/projectmanager.h>

#include <QAction>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBrowser>
#include <QToolButton>
#include <QVBoxLayout>

namespace ClaudeCode::Internal {

ClaudeOutputPane::ClaudeOutputPane(QObject *parent)
    : Core::IOutputPane(parent)
{
    setId(Constants::OUTPUT_PANE_ID);
    setDisplayName(Tr::tr("Claude Code"));
    setPriorityInStatusBar(20);
}

ClaudeOutputPane::~ClaudeOutputPane()
{
    if (m_process) {
        m_process->kill();
        m_process->waitForFinished(3000);
    }
    delete m_mainWidget;
}

void ClaudeOutputPane::setupUi(QWidget *parent)
{
    m_mainWidget = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(m_mainWidget);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Output area
    m_outputView = new QTextBrowser(m_mainWidget);
    m_outputView->setReadOnly(true);
    m_outputView->setOpenExternalLinks(false);
    m_outputView->setFont(QFont("Consolas", 10));
    m_outputView->document()->setDefaultStyleSheet(
        "body { margin: 4px; }"
        ".user-msg { background-color: #1a3a5c; color: #e0e0e0; padding: 8px; "
        "  border-radius: 4px; margin: 4px 0; }"
        ".claude-msg { background-color: #2d2d2d; color: #e0e0e0; padding: 8px; "
        "  border-radius: 4px; margin: 4px 0; }"
        ".system-msg { color: #888888; font-style: italic; padding: 4px; margin: 2px 0; }"
        ".label { font-weight: bold; color: #7cb7ff; }"
        ".claude-label { font-weight: bold; color: #c084fc; }"
        "pre { background-color: #1e1e1e; padding: 6px; border-radius: 3px; "
        "  font-family: Consolas, monospace; white-space: pre-wrap; }"
        "code { background-color: #1e1e1e; padding: 1px 4px; border-radius: 2px; "
        "  font-family: Consolas, monospace; }"
    );

    // Input area
    auto *inputWidget = new QWidget(m_mainWidget);
    auto *inputLayout = new QHBoxLayout(inputWidget);
    inputLayout->setContentsMargins(4, 4, 4, 4);
    inputLayout->setSpacing(4);

    m_inputEdit = new QPlainTextEdit(inputWidget);
    m_inputEdit->setPlaceholderText(Tr::tr("Type a message... (Ctrl+Enter to send)"));
    m_inputEdit->setMaximumHeight(100);
    m_inputEdit->setFont(QFont("Consolas", 10));
    m_inputEdit->installEventFilter(this);

    auto *buttonLayout = new QVBoxLayout;
    buttonLayout->setSpacing(2);

    m_sendButton = new QToolButton(inputWidget);
    m_sendButton->setText(Tr::tr("Send"));
    m_sendButton->setToolTip(Tr::tr("Send message (Ctrl+Enter)"));
    connect(m_sendButton, &QToolButton::clicked, this, &ClaudeOutputPane::onSendClicked);

    m_stopButton = new QToolButton(inputWidget);
    m_stopButton->setText(Tr::tr("Stop"));
    m_stopButton->setToolTip(Tr::tr("Stop Claude process"));
    m_stopButton->setEnabled(false);
    connect(m_stopButton, &QToolButton::clicked, this, &ClaudeOutputPane::onStopClicked);

    buttonLayout->addWidget(m_sendButton);
    buttonLayout->addWidget(m_stopButton);
    buttonLayout->addStretch();

    inputLayout->addWidget(m_inputEdit);
    inputLayout->addLayout(buttonLayout);

    // Splitter
    auto *splitter = new QSplitter(Qt::Vertical, m_mainWidget);
    splitter->addWidget(m_outputView);
    splitter->addWidget(inputWidget);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);

    mainLayout->addWidget(splitter);

    appendSystemMessage(Tr::tr("Claude Code plugin ready. Type a message or use "
                               "Tools > Claude Code menu actions."));
}

QWidget *ClaudeOutputPane::outputWidget(QWidget *parent)
{
    if (!m_mainWidget)
        setupUi(parent);
    return m_mainWidget;
}

QList<QWidget *> ClaudeOutputPane::toolBarWidgets() const
{
    if (m_newChatButton)
        return {m_newChatButton};
    // Create button lazily (const_cast needed because Qt Creator API is const)
    auto *self = const_cast<ClaudeOutputPane *>(this);
    self->m_newChatButton = new QToolButton;
    self->m_newChatButton->setText(Tr::tr("New Chat"));
    self->m_newChatButton->setToolTip(Tr::tr("Start a new conversation"));
    connect(m_newChatButton, &QToolButton::clicked, self, &ClaudeOutputPane::startNewChat);
    return {m_newChatButton};
}

void ClaudeOutputPane::clearContents()
{
    if (m_outputView)
        m_outputView->clear();
}

void ClaudeOutputPane::setFocus()
{
    if (m_inputEdit)
        m_inputEdit->setFocus();
}

bool ClaudeOutputPane::hasFocus() const
{
    return m_inputEdit && m_inputEdit->hasFocus();
}

bool ClaudeOutputPane::canFocus() const
{
    return true;
}

bool ClaudeOutputPane::canNavigate() const { return false; }
bool ClaudeOutputPane::canNext() const { return false; }
bool ClaudeOutputPane::canPrevious() const { return false; }
void ClaudeOutputPane::goToNext() {}
void ClaudeOutputPane::goToPrev() {}

void ClaudeOutputPane::sendMessage(const QString &message)
{
    if (message.trimmed().isEmpty())
        return;

    appendUserMessage(message);
    runClaude(message);
}

void ClaudeOutputPane::sendCodeWithMessage(const QString &code, const QString &filePath,
                                           const QString &message)
{
    QString prompt;
    if (!filePath.isEmpty())
        prompt += QString("File: %1\n\n").arg(filePath);
    prompt += QString("```\n%1\n```\n\n%2").arg(code, message);

    appendUserMessage(prompt);
    runClaude(prompt);
}

void ClaudeOutputPane::startNewChat()
{
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(3000);
    }
    m_hasPreviousConversation = false;
    appendSystemMessage(Tr::tr("--- New conversation started ---"));
}

void ClaudeOutputPane::onSendClicked()
{
    if (!m_inputEdit)
        return;

    const QString text = m_inputEdit->toPlainText().trimmed();
    if (text.isEmpty())
        return;

    m_inputEdit->clear();
    sendMessage(text);
}

void ClaudeOutputPane::onStopClicked()
{
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        appendSystemMessage(Tr::tr("Process stopped by user."));
    }
}

void ClaudeOutputPane::onReadyReadStdout()
{
    if (!m_process)
        return;

    const QString output = QString::fromUtf8(m_process->readAllStandardOutput());
    m_accumulatedOutput += stripAnsiCodes(output);

    // Update the last claude message block in real-time
    // Find the last claude-msg div and update its content
    QTextCursor cursor = m_outputView->textCursor();
    cursor.movePosition(QTextCursor::End);
    m_outputView->setTextCursor(cursor);

    // Remove the previous partial response and re-append
    // For simplicity, we append new chunks directly
    QString escaped = output.toHtmlEscaped();
    escaped.replace('\n', "<br>");
    m_outputView->insertHtml(stripAnsiCodes(escaped));

    // Auto-scroll
    QScrollBar *sb = m_outputView->verticalScrollBar();
    sb->setValue(sb->maximum());
}

void ClaudeOutputPane::onReadyReadStderr()
{
    if (!m_process)
        return;

    const QString errOutput = QString::fromUtf8(m_process->readAllStandardError());
    if (!errOutput.trimmed().isEmpty()) {
        appendSystemMessage(Tr::tr("stderr: %1").arg(stripAnsiCodes(errOutput).trimmed()));
    }
}

void ClaudeOutputPane::onProcessFinished(int exitCode, QProcess::ExitStatus status)
{
    setRunning(false);

    if (status == QProcess::CrashExit) {
        appendSystemMessage(Tr::tr("Claude process crashed."));
    } else if (exitCode != 0) {
        appendSystemMessage(Tr::tr("Claude exited with code %1.").arg(exitCode));
    } else {
        m_hasPreviousConversation = true;
    }

    // Ensure final newline in output
    if (!m_accumulatedOutput.isEmpty()) {
        QScrollBar *sb = m_outputView->verticalScrollBar();
        sb->setValue(sb->maximum());
    }
    m_accumulatedOutput.clear();
}

void ClaudeOutputPane::appendUserMessage(const QString &text)
{
    QString escaped = text.toHtmlEscaped();
    escaped.replace('\n', "<br>");
    const QString html = QString(
        "<div class='user-msg'>"
        "<span class='label'>You:</span><br>%1"
        "</div><br>"
    ).arg(escaped);
    m_outputView->append("");
    m_outputView->insertHtml(html);

    QScrollBar *sb = m_outputView->verticalScrollBar();
    sb->setValue(sb->maximum());
}

void ClaudeOutputPane::appendClaudeResponse(const QString &text)
{
    QString escaped = text.toHtmlEscaped();
    escaped.replace('\n', "<br>");
    const QString html = QString(
        "<div class='claude-msg'>"
        "<span class='claude-label'>Claude:</span><br>%1"
        "</div><br>"
    ).arg(escaped);
    m_outputView->append("");
    m_outputView->insertHtml(html);

    QScrollBar *sb = m_outputView->verticalScrollBar();
    sb->setValue(sb->maximum());
}

void ClaudeOutputPane::appendSystemMessage(const QString &text)
{
    QString escaped = text.toHtmlEscaped();
    escaped.replace('\n', "<br>");
    const QString html = QString("<div class='system-msg'>%1</div><br>").arg(escaped);
    m_outputView->append("");
    m_outputView->insertHtml(html);

    QScrollBar *sb = m_outputView->verticalScrollBar();
    sb->setValue(sb->maximum());
}

void ClaudeOutputPane::runClaude(const QString &prompt)
{
    if (m_process && m_process->state() != QProcess::NotRunning) {
        appendSystemMessage(Tr::tr("Claude is already running. Please wait or stop it."));
        return;
    }

    if (!m_process) {
        m_process = new QProcess(this);
        connect(m_process, &QProcess::readyReadStandardOutput,
                this, &ClaudeOutputPane::onReadyReadStdout);
        connect(m_process, &QProcess::readyReadStandardError,
                this, &ClaudeOutputPane::onReadyReadStderr);
        connect(m_process, &QProcess::finished,
                this, &ClaudeOutputPane::onProcessFinished);
        connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            qDebug() << m_process->readAllStandardOutput();
            if (error == QProcess::FailedToStart) {
                appendSystemMessage(Tr::tr(
                    "Failed to start claude. Make sure 'claude' CLI is installed and in PATH.\n"
                    "Install: npm install -g @anthropic-ai/claude-code"));
            }
            setRunning(false);
        });
    }

    const QString dir = workingDirectory();
    if (!dir.isEmpty())
        m_process->setWorkingDirectory(dir);

    // Insert Claude response header
    m_outputView->append("");
    m_outputView->insertHtml(
        "<div class='claude-msg'>"
        "<span class='claude-label'>Claude:</span><br>");

    QStringList args;
    args << "-p"; // print mode (non-interactive)
    if (m_hasPreviousConversation)
        args << "-c"; // continue last conversation

    m_process->start("claude.cmd", args);
    if (m_process->waitForStarted(5000)) {
        m_process->write(prompt.toUtf8());
        m_process->closeWriteChannel();
        setRunning(true);
        m_accumulatedOutput.clear();
    }
}

QString ClaudeOutputPane::stripAnsiCodes(const QString &text) const
{
    static const QRegularExpression ansiRegex("\x1b\\[[0-9;]*[a-zA-Z]");
    QString result = text;
    result.remove(ansiRegex);
    return result;
}

QString ClaudeOutputPane::workingDirectory() const
{
    if (auto *project = ProjectExplorer::ProjectManager::startupProject())
        return project->projectDirectory().toFSPathString();
    return {};
}

void ClaudeOutputPane::setRunning(bool running)
{
    if (m_sendButton)
        m_sendButton->setEnabled(!running);
    if (m_stopButton)
        m_stopButton->setEnabled(running);
    if (m_inputEdit)
        m_inputEdit->setEnabled(!running);
}

bool ClaudeOutputPane::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == m_inputEdit && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        if ((keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter)
            && keyEvent->modifiers() & Qt::ControlModifier) {
            onSendClicked();
            return true;
        }
    }
    return Core::IOutputPane::eventFilter(obj, event);
}

} // namespace ClaudeCode::Internal
