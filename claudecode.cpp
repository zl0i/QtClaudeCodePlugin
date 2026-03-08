#include "claudecodeconstants.h"
#include "claudecodetr.h"
#include "claudeoutputpane.h"

#include <coreplugin/actionmanager/actioncontainer.h>
#include <coreplugin/actionmanager/actionmanager.h>
#include <coreplugin/coreconstants.h>
#include <coreplugin/editormanager/editormanager.h>
#include <coreplugin/icore.h>
#include <coreplugin/idocument.h>

#include <extensionsystem/iplugin.h>

#include <qmenu.h>
#include <texteditor/texteditor.h>

#include <utils/fileutils.h>

#include <QAction>
#include <QInputDialog>
#include <QMainWindow>

using namespace Core;

namespace ClaudeCode::Internal {

class ClaudeCodePlugin final : public ExtensionSystem::IPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QtCreatorPlugin" FILE "ClaudeCode.json")

public:
    ClaudeCodePlugin() = default;

    ~ClaudeCodePlugin() final = default;

    void initialize() final
    {
        m_outputPane = new ClaudeOutputPane(this);

        // --- Menu ---
        auto *menu = ActionManager::createMenu(Constants::MENU_ID);
        menu->menu()->setTitle(Tr::tr("Claude Code"));
        ActionManager::actionContainer(Core::Constants::M_TOOLS)->addMenu(menu);

        // Toggle Pane
        ActionBuilder(this, Constants::TOGGLE_PANE_ID)
            .addToContainer(Constants::MENU_ID)
            .setText(Tr::tr("Show Claude Code Panel"))
            .setDefaultKeySequence(Tr::tr("Ctrl+Shift+C"))
            .addOnTriggered(this, &ClaudeCodePlugin::togglePane);

        // Send Selection
        ActionBuilder(this, Constants::SEND_SELECTION_ID)
            .addToContainer(Constants::MENU_ID)
            .setText(Tr::tr("Send Selection to Claude"))
            .setDefaultKeySequence(Tr::tr("Ctrl+Alt+C"))
            .addOnTriggered(this, &ClaudeCodePlugin::sendSelection);

        // Explain Current File
        ActionBuilder(this, Constants::EXPLAIN_FILE_ID)
            .addToContainer(Constants::MENU_ID)
            .setText(Tr::tr("Explain Current File"))
            .addOnTriggered(this, &ClaudeCodePlugin::explainFile);

        // New Chat
        ActionBuilder(this, Constants::NEW_CHAT_ID)
            .addToContainer(Constants::MENU_ID)
            .setText(Tr::tr("New Conversation"))
            .addOnTriggered(this, [this] {
                m_outputPane->startNewChat();
                m_outputPane->popup(IOutputPane::ModeSwitch);
            });
    }

    void extensionsInitialized() final {}

    ShutdownFlag aboutToShutdown() final
    {
        return SynchronousShutdown;
    }

private:
    void togglePane()
    {
        if (!m_outputPane)
            return;
        m_outputPane->popup(IOutputPane::ModeSwitch | IOutputPane::WithFocus);
    }

    void sendSelection()
    {
        auto *editorWidget = TextEditor::TextEditorWidget::currentTextEditorWidget();
        if (!editorWidget) {
            showPane();
            return;
        }

        const QString selectedText = editorWidget->textCursor().selectedText();
        if (selectedText.isEmpty()) {
            showPane();
            return;
        }

        QString filePath;
        if (auto *doc = EditorManager::currentDocument())
            filePath = doc->filePath().toUrlishString();

        // Ask user what to do with the selection
        bool ok = false;
        const QString message = QInputDialog::getText(
            ICore::dialogParent(),
            Tr::tr("Ask Claude about Selection"),
            Tr::tr("What would you like to ask about this code?"),
            QLineEdit::Normal,
            Tr::tr("Explain this code"),
            &ok);

        if (!ok || message.trimmed().isEmpty())
            return;

        showPane();
        // QTextCursor uses paragraph separator (U+2029), replace with newlines
        QString cleanedText = selectedText;
        cleanedText.replace(QChar::ParagraphSeparator, '\n');
        m_outputPane->sendCodeWithMessage(cleanedText, filePath, message);
    }

    void explainFile()
    {
        auto *doc = EditorManager::currentDocument();
        if (!doc)
            return;

        const QString filePath = doc->filePath().toUrlishString();
        const auto content = doc->filePath().fileContents();
        if (!content) {
            return;
        }

        showPane();

        const QString fileContent = QString::fromUtf8(content.value());
        const QString prompt = QString(
            "Please explain the following file: %1\n\n```\n%2\n```\n\n"
            "Provide a concise overview of what this file does, its key components, "
            "and any important patterns or issues you notice."
        ).arg(filePath, fileContent);

        m_outputPane->sendMessage(prompt);
    }

    void showPane()
    {
        if (m_outputPane)
            m_outputPane->popup(IOutputPane::ModeSwitch | IOutputPane::WithFocus);
    }

    ClaudeOutputPane *m_outputPane = nullptr;
};

} // namespace ClaudeCode::Internal

#include <claudecode.moc>
