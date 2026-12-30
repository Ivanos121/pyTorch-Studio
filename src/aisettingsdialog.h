#ifndef AISETTINGSDIALOG_H
#define AISETTINGSDIALOG_H

#include <QDialog>
#include "aisettings.h"

class QListWidget;
class QStackedWidget;
class QRadioButton;
class QLineEdit;
class QLabel;
class QListWidgetItem;
class QPlainTextEdit;
class QSlider;
class QDoubleSpinBox;
class QSpinBox;
class QCheckBox;
class QPushButton;
class QToolButton;

// Модальный диалог «Настройки ИИ-ассистента».
// Каркас повторяет PreferencesDialog: список категорий слева + QStackedWidget
// справа. Страницы:
//   0 — Провайдеры и подключение к моделям
//   1 — Автоматический сбор контекста
//   2 — Шаблоны быстрых команд
//   3 — Генерация (системный промпт, параметры запроса)
// Изменения фиксируются в Config/ai_settings.json (скаляры и списки) и в
// системном хранилище ключей (API-ключ — только через secret-tool).
class AiSettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit AiSettingsDialog(QWidget *parent = nullptr);

    // Итоговые настройки после нажатия «Сохранить».
    const AiSettings &settings() const { return m_settings; }

    // Открыть диалог сразу на нужной странице (0 — провайдеры/агенты).
    void setCurrentPage(int page);

private:
    void setupUi();
    QWidget *buildProvidersPage();
    QWidget *buildContextPage();
    QWidget *buildCommandsPage();
    QWidget *buildGenerationPage();

    // Загрузка модели m_settings в контролы / выгрузка во временную модель.
    void loadIntoUi();
    void applyToModel();

    // Служебное
    void refreshSecretStatus();
    void refreshModelList();
    void refreshProviderFieldStates();
    void refreshCommandEditor();
    void onCommandSelectionChanged();
    void onProviderTypeChanged();
    void onAddModel();
    void onRemoveModel();
    void onCheckModels();

    void onSaveClicked();

    AiSettings m_settings;          // текущее состояние (рабочая копия)
    QString    m_settingsPath;

    // --- Каркас
    QListWidget    *m_listWidget   = nullptr;
    QStackedWidget *m_pageStack    = nullptr;

    // --- Страница 0: Провайдеры
    QLineEdit    *m_providerName   = nullptr;
    QRadioButton *m_rbLocal        = nullptr;
    QRadioButton *m_rbRemote       = nullptr;
    QLineEdit    *m_baseUrl        = nullptr;
    QLineEdit    *m_apiKey         = nullptr;
    QToolButton  *m_btnEye         = nullptr;
    QPushButton  *m_btnSaveKey     = nullptr;
    QLabel       *m_secretStatus   = nullptr;
    QPushButton  *m_btnCheckModels = nullptr;
    QLabel       *m_checkStatus    = nullptr;
    QListWidget  *m_modelList      = nullptr;
    QPushButton  *m_btnAddModel    = nullptr;
    QPushButton  *m_btnDelModel    = nullptr;

    // --- Страница 1: Контекст
    QCheckBox *m_cbAttachSelection = nullptr;
    QCheckBox *m_cbSendDiagnostics = nullptr;
    QCheckBox *m_cbReadLog         = nullptr;
    QSpinBox  *m_spMaxTokens       = nullptr;
    QSpinBox  *m_spMaxFileLines    = nullptr;
    QCheckBox *m_cbSendOnEnter     = nullptr;
    QCheckBox *m_cbAutoScroll      = nullptr;
    QCheckBox *m_cbCopyReplies     = nullptr;
    QCheckBox *m_cbAutoApproveWrites = nullptr;

    // --- Страница 2: Команды
    QListWidget   *m_cmdList       = nullptr;
    QLineEdit     *m_cmdName       = nullptr;
    QPlainTextEdit*m_cmdPrompt     = nullptr;
    QPushButton   *m_btnCmdNew     = nullptr;
    QPushButton   *m_btnCmdDel     = nullptr;
    QPushButton   *m_btnCmdReset   = nullptr;

    // --- Страница 3: Генерация
    QPlainTextEdit *m_systemPrompt = nullptr;
    QSlider        *m_tempSlider   = nullptr;
    QDoubleSpinBox *m_tempSpin     = nullptr;
    QSpinBox       *m_spLocalTimeout  = nullptr;
    QSpinBox       *m_spRemoteTimeout = nullptr;
    QCheckBox      *m_cbStream     = nullptr;

    bool m_loading = false;         // защита от рекурсивных сигналов при загрузке
};

#endif // AISETTINGSDIALOG_H
