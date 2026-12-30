#include "aisettingsdialog.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QListWidget>
#include <QStackedWidget>
#include <QRadioButton>
#include <QButtonGroup>
#include <QComboBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSlider>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <QToolButton>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QSplitter>
#include <QScrollArea>
#include <QFrame>
#include <QRegularExpression>
#include <QFileInfo>

// ---------------------------------------------------------------------------
//  Палитра — согласована с AiChatWidget / общей светлой темой IDE
// ---------------------------------------------------------------------------
namespace {
const char *kBorder = "#d8dee4";
const char *kText   = "#334155";
const char *kMuted  = "#64748b";
const char *kAccent = "#10b981";

// Единая геометрия контролов диалога: все поля и кнопки одной высоты.
// Раньше QFormLayout «гулял»: строки 21–28 px, спинбоксы 31, кнопки 27–34.
constexpr int kCtlHeight = 30;
constexpr int kCtlRadius = 6;

// Поля ввода в стиле Breeze: те же рамка/фон и голубая подсветка #3daee9,
// что и в остальной IDE (см. breezeComboStyleSheet() в neuro_programm.cpp).
// Спинбоксы получили собственные плоские степперы с SVG-шевронами — иначе
// Fusion рисовал их «системными» треугольниками, выбиваясь из темы.
const char *kFieldQss =
    "QLineEdit, QSpinBox, QDoubleSpinBox, QPlainTextEdit, QComboBox {"
    "  border:1px solid #bdc3c7; border-radius:3px;"
    "  background:#fcfcfc; color:#232629;"
    "  padding:0 8px; font-size:12px; }"
    "QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover, QComboBox:hover {"
    "  border-color:#3daee9; }"
    "QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QPlainTextEdit:focus,"
    "QComboBox:focus { border-color:#3daee9; }"
    "QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled {"
    "  background:#f1f5f9; color:#94a3b8; }"
    "QPlainTextEdit { padding:6px 8px; }"
    "QSpinBox, QDoubleSpinBox { padding-right:20px; }"
    "QSpinBox::up-button, QDoubleSpinBox::up-button,"
    "QSpinBox::down-button, QDoubleSpinBox::down-button {"
    "  subcontrol-origin:border; width:18px; border:none; background:transparent; }"
    "QSpinBox::up-button, QDoubleSpinBox::up-button { subcontrol-position:top right; }"
    "QSpinBox::down-button, QDoubleSpinBox::down-button {"
    "  subcontrol-position:bottom right; }"
    "QSpinBox::up-arrow, QDoubleSpinBox::up-arrow {"
    "  image:url(:/Data/system_icons/chevron-up.svg); width:9px; height:9px; }"
    "QSpinBox::down-arrow, QDoubleSpinBox::down-arrow {"
    "  image:url(:/Data/system_icons/chevron-down.svg); width:9px; height:9px; }"
    "QComboBox::drop-down {"
    "  subcontrol-origin:padding; subcontrol-position:center right;"
    "  width:20px; border:none; background:transparent; }"
    "QComboBox::down-arrow {"
    "  image:url(:/Data/system_icons/chevron-down.svg); width:12px; height:12px; }"
    "QComboBox QAbstractItemView {"
    "  border:1px solid #bdc3c7; background:#ffffff; color:#232629;"
    "  selection-background-color:#3daee9; selection-color:#ffffff; outline:0; }";

const char *kDialogStyle =
    "QDialog { background: #ffffff; }"
    "QListWidget#aiSetCategories {"
    "  background:#f8fafc; border:1px solid #d8dee4; border-radius:8px;"
    "  padding:6px; outline:0; font-size:12px; }"
    "QListWidget#aiSetCategories::item {"
    "  padding:8px 10px; border-radius:6px; color:#334155; }"
    "QListWidget#aiSetCategories::item:selected {"
    "  background:#e0f2fe; color:#0f172a; font-weight:600; }"
    "QListWidget#aiSetCategories::item:hover { background:#eef2f7; }"
    "QStackedWidget#aiSetPages { background:#ffffff; }"
    // margin-top оставляет место НАД рамкой под заголовок, padding-top —
    // зазор между рамкой и содержимым. Без большего padding-top первая
    // строка содержимого наезжала на заголовок группы.
    "QGroupBox {"
    "  border:1px solid #d8e0e8; border-radius:6px; margin-top:14px;"
    "  font-weight:600; color:#334155; font-size:12px; padding-top:8px; }"
    "QGroupBox::title {"
    "  subcontrol-origin:margin; subcontrol-position:top left;"
    "  left:10px; top:2px; padding:0 4px; background:#ffffff; }"
    "QPushButton {"
    "  border:1px solid #bdc3c7; border-radius:3px; background:#fcfcfc;"
    "  color:#232629; padding:0 12px; font-size:12px; }"
    "QPushButton:hover { background:#eef6fd; border-color:#3daee9; }"
    "QPushButton:pressed { background:#e2e8f0; }"
    "QPushButton:disabled { color:#94a3b8; background:#f1f5f9; }"
    "QPushButton#aiSetSaveBtn {"
    "  background:#10b981; color:#ffffff; border:none; font-weight:600; }"
    "QPushButton#aiSetSaveBtn:hover { background:#059669; }"
    "QPushButton#aiSetSaveBtn:disabled { background:#94a3b8; }"
    "QToolButton {"
    "  border:1px solid #bdc3c7; border-radius:3px; background:#fcfcfc;"
    "  color:#232629; padding:0 8px; font-size:12px; }"
    "QToolButton:hover { background:#eef6fd; border-color:#3daee9; }"
    "QToolButton:checked { background:#d7ecfb; border-color:#3daee9; }"
    "QListWidget#aiSetModels, QListWidget#aiSetCommands {"
    "  border:1px solid #d8dee4; border-radius:8px; padding:4px;"
    "  background:#ffffff; font-size:12px; }"
    "QListWidget#aiSetModels::item, QListWidget#aiSetCommands::item {"
    "  padding:4px 6px; border-radius:4px; }"
    "QListWidget#aiSetCommands::item:selected { background:#e0f2fe; color:#0f172a; }"
    "QRadioButton, QCheckBox { color:#334155; font-size:12px; spacing:6px; }"
    "QLabel { color:#334155; font-size:12px; }"
    "QLabel#aiSetHint { color:#64748b; font-size:11px; }"
    "QSlider::groove:horizontal { height:4px; background:#e2e8f0; border-radius:2px; }"
    "QSlider::handle:horizontal { width:14px; margin:-6px 0; border-radius:7px;"
    "  background:#10b981; }";

// Полный QSS диалога: каркас + поля Breeze (поля идут последними, чтобы их
// правила не перекрывались общими).
QString dialogStyleSheet()
{
    return QString::fromLatin1(kDialogStyle) + QString::fromLatin1(kFieldQss);
}

// Все поля и кнопки одной высоты. Вызывается после построения UI: QSS-отступы
// дают разную высоту (21/28/31/34 px), а ряд в QFormLayout должен совпадать.
void unifyControlHeights(QWidget *root)
{
    if (!root) return;

    for (QLineEdit *w : root->findChildren<QLineEdit *>())
        w->setFixedHeight(kCtlHeight);
    for (QSpinBox *w : root->findChildren<QSpinBox *>())
        w->setFixedHeight(kCtlHeight);
    for (QDoubleSpinBox *w : root->findChildren<QDoubleSpinBox *>())
        w->setFixedHeight(kCtlHeight);
    for (QComboBox *w : root->findChildren<QComboBox *>())
        w->setFixedHeight(kCtlHeight);
    // Многострочные поля высоту не фиксируем — она у них своя по смыслу.
    for (QPushButton *w : root->findChildren<QPushButton *>())
        w->setFixedHeight(kCtlHeight);
    for (QToolButton *w : root->findChildren<QToolButton *>()) {
        // Кнопки-иконки (+ / 🗑 / 👁) — квадрат, как в панели чата.
        if (w->text().trimmed().size() <= 2) w->setFixedSize(kCtlHeight, kCtlHeight);
        else                                w->setFixedHeight(kCtlHeight);
    }
    for (QRadioButton *w : root->findChildren<QRadioButton *>())
        w->setFixedHeight(kCtlHeight > 0 ? qMin(kCtlHeight, w->sizeHint().height()) : kCtlHeight);
    for (QCheckBox *w : root->findChildren<QCheckBox *>())
        w->setMinimumHeight(qMin(kCtlHeight, qMax(20, w->sizeHint().height())));
}
} // namespace

AiSettingsDialog::AiSettingsDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("aiSettingsDialog"));
    setWindowTitle(QStringLiteral("Настройки ИИ-Ассистента"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("preferences-system")));
    setMinimumSize(760, 560);
    resize(820, 600);
    setStyleSheet(dialogStyleSheet());

    this->m_settingsPath = AiSettings::defaultPath();
    this->m_settings.load(this->m_settingsPath);

    this->setupUi();
    this->loadIntoUi();
    // Выравнивание делаем ПОСЛЕ загрузки данных: часть полей появляется/меняет
    // размер только тогда (например, статус проверки моделей).
    unifyControlHeights(this);
}

// ---------------------------------------------------------------------------
//  Переход на нужную страницу (0 — провайдеры/агенты)
// ---------------------------------------------------------------------------
void AiSettingsDialog::setCurrentPage(int page)
{
    if (!this->m_listWidget || !this->m_pageStack) return;
    const int last = this->m_listWidget->count() - 1;
    const int row  = qBound(0, page, last);
    this->m_listWidget->setCurrentRow(row);
    this->m_pageStack->setCurrentIndex(row);
}

// ---------------------------------------------------------------------------
//  Каркас: список категорий слева + стек страниц справа + кнопки снизу
// ---------------------------------------------------------------------------
void AiSettingsDialog::setupUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 10);
    root->setSpacing(10);

    // Заголовок окна.
    auto *titleRow = new QHBoxLayout;
    auto *titleIcon = new QLabel(this);
    titleIcon->setPixmap(QIcon::fromTheme(QStringLiteral("preferences-system"))
                             .pixmap(16, 16));
    auto *titleTxt = new QLabel(QStringLiteral("Настройки ИИ-Ассистента"), this);
    titleTxt->setStyleSheet(QStringLiteral(
        "QLabel { font-weight:600; font-size:13px; color:#0f172a; }"));
    titleRow->addWidget(titleIcon, 0);
    titleRow->addWidget(titleTxt, 0);
    titleRow->addStretch(1);
    root->addLayout(titleRow);

    // Контентная часть.
    auto *content = new QHBoxLayout;
    content->setContentsMargins(0, 0, 0, 0);
    content->setSpacing(10);

    this->m_listWidget = new QListWidget(this);
    this->m_listWidget->setObjectName(QStringLiteral("aiSetCategories"));
    this->m_listWidget->setFixedWidth(190);
    this->m_listWidget->setFrameShape(QFrame::NoFrame);
    this->m_listWidget->addItems({
        QStringLiteral("🔌  Провайдеры"),
        QStringLiteral("🧠  Контекст"),
        QStringLiteral("⚡  Быстрые команды"),
        QStringLiteral("⚙  Генерация"),
    });

    this->m_pageStack = new QStackedWidget(this);
    this->m_pageStack->setObjectName(QStringLiteral("aiSetPages"));
    this->m_pageStack->addWidget(this->buildProvidersPage());   // 0
    this->m_pageStack->addWidget(this->buildContextPage());     // 1
    this->m_pageStack->addWidget(this->buildCommandsPage());    // 2
    this->m_pageStack->addWidget(this->buildGenerationPage());  // 3

    connect(this->m_listWidget, &QListWidget::currentRowChanged,
            this->m_pageStack, &QStackedWidget::setCurrentIndex);
    this->m_listWidget->setCurrentRow(0);

    content->addWidget(this->m_listWidget, 0);
    content->addWidget(this->m_pageStack, 1);
    root->addLayout(content, 1);

    // Подпись пути настроек + кнопки.
    auto *bottom = new QHBoxLayout;
    auto *pathLabel = new QLabel(QStringLiteral("Файл настроек: %1")
                                     .arg(this->m_settingsPath), this);
    pathLabel->setObjectName(QStringLiteral("aiSetHint"));
    pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pathLabel->setToolTip(this->m_settingsPath);

    auto *btnCancel = new QPushButton(QStringLiteral("Отмена"), this);
    auto *btnSave   = new QPushButton(QStringLiteral("Сохранить"), this);
    btnSave->setObjectName(QStringLiteral("aiSetSaveBtn"));
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(btnSave,   &QPushButton::clicked, this, &AiSettingsDialog::onSaveClicked);

    bottom->addWidget(pathLabel, 1);
    bottom->addWidget(btnCancel, 0);
    bottom->addWidget(btnSave, 0);
    root->addLayout(bottom);
}

// ---------------------------------------------------------------------------
//  Страница 0 — Провайдеры и подключение к моделям
// ---------------------------------------------------------------------------
QWidget *AiSettingsDialog::buildProvidersPage()
{
    auto *page = new QWidget(this);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(10, 6, 10, 6);
    lay->setSpacing(10);

    auto *head = new QLabel(QStringLiteral("Провайдеры и подключение к моделям"), page);
    head->setStyleSheet(QStringLiteral("QLabel { font-weight:600; font-size:12px; color:#0f172a; }"));
    lay->addWidget(head);

    // --- Подключение ---
    auto *conn = new QGroupBox(QStringLiteral("Подключение"), page);
    auto *form = new QFormLayout(conn);
    form->setContentsMargins(10, 12, 10, 8);
    form->setSpacing(8);
    form->setRowWrapPolicy(QFormLayout::DontWrapRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    this->m_providerName = new QLineEdit(conn);
    this->m_providerName->setPlaceholderText(QStringLiteral("Название провайдера"));
    form->addRow(QStringLiteral("Название:"), this->m_providerName);

    auto *typeBox = new QWidget(conn);
    auto *typeLay = new QHBoxLayout(typeBox);
    typeLay->setContentsMargins(0, 0, 0, 0);
    typeLay->setSpacing(14);
    this->m_rbLocal  = new QRadioButton(QStringLiteral("Локальный сервер"), typeBox);
    this->m_rbRemote = new QRadioButton(QStringLiteral("Внешний API"), typeBox);
    auto *grp = new QButtonGroup(this);
    grp->addButton(this->m_rbLocal);
    grp->addButton(this->m_rbRemote);
    typeLay->addWidget(this->m_rbLocal);
    typeLay->addWidget(this->m_rbRemote);
    typeLay->addStretch(1);
    form->addRow(QStringLiteral("Тип:"), typeBox);

    this->m_baseUrl = new QLineEdit(conn);
    this->m_baseUrl->setPlaceholderText(QStringLiteral("http://localhost:11434/v1"));
    form->addRow(QStringLiteral("Base URL:"), this->m_baseUrl);

    auto *keyRow = new QWidget(conn);
    auto *keyLay = new QHBoxLayout(keyRow);
    keyLay->setContentsMargins(0, 0, 0, 0);
    keyLay->setSpacing(6);
    this->m_apiKey = new QLineEdit(keyRow);
    this->m_apiKey->setEchoMode(QLineEdit::Password);
    this->m_apiKey->setPlaceholderText(QStringLiteral("API key"));
    this->m_btnEye = new QToolButton(keyRow);
    this->m_btnEye->setText(QStringLiteral("👁"));
    this->m_btnEye->setCheckable(true);
    this->m_btnEye->setToolTip(QStringLiteral("Показать / скрыть ключ"));
    connect(this->m_btnEye, &QToolButton::toggled, this, [this](bool on) {
        this->m_apiKey->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
    });
    this->m_btnSaveKey = new QPushButton(QStringLiteral("Сохранить ключ"), keyRow);
    this->m_btnSaveKey->setToolTip(
        QStringLiteral("Сохранить в системном хранилище секретов (secret-tool)"));
    connect(this->m_btnSaveKey, &QPushButton::clicked, this, [this]() {
        if (this->m_apiKey->text().isEmpty()) return;
        AiSecrets::store(this->m_apiKey->text(), AiSecrets::defaultUser());
        this->refreshSecretStatus();
    });
    keyLay->addWidget(this->m_apiKey, 1);
    keyLay->addWidget(this->m_btnEye, 0);
    keyLay->addWidget(this->m_btnSaveKey, 0);
    form->addRow(QStringLiteral("API Key:"), keyRow);

    this->m_secretStatus = new QLabel(conn);
    this->m_secretStatus->setObjectName(QStringLiteral("aiSetHint"));
    form->addRow(QString(), this->m_secretStatus);

    lay->addWidget(conn);

    // --- Проверка и статус ---
    auto *checkRow = new QHBoxLayout;
    checkRow->setSpacing(10);
    this->m_btnCheckModels = new QPushButton(
        QStringLiteral("🔄  Проверить и обновить список моделей"), page);
    connect(this->m_btnCheckModels, &QPushButton::clicked,
            this, &AiSettingsDialog::onCheckModels);
    this->m_checkStatus = new QLabel(page);
    this->m_checkStatus->setObjectName(QStringLiteral("aiSetHint"));
    checkRow->addWidget(this->m_btnCheckModels, 0);
    checkRow->addWidget(this->m_checkStatus, 1);
    lay->addLayout(checkRow);

    // --- Активные модели ---
    auto *modelsBox = new QGroupBox(
        QStringLiteral("Активные модели (отображаются в списке чата)"), page);
    auto *modelsLay = new QVBoxLayout(modelsBox);
    modelsLay->setContentsMargins(10, 12, 10, 8);
    modelsLay->setSpacing(6);

    this->m_modelList = new QListWidget(modelsBox);
    this->m_modelList->setObjectName(QStringLiteral("aiSetModels"));
    modelsLay->addWidget(this->m_modelList, 1);

    auto *modelBtnRow = new QHBoxLayout;
    modelBtnRow->setSpacing(6);
    this->m_btnAddModel = new QPushButton(QStringLiteral("+"), modelsBox);
    this->m_btnAddModel->setFixedWidth(36);
    this->m_btnAddModel->setToolTip(QStringLiteral("Добавить модель"));
    this->m_btnDelModel = new QPushButton(QStringLiteral("🗑"), modelsBox);
    this->m_btnDelModel->setFixedWidth(36);
    this->m_btnDelModel->setToolTip(QStringLiteral("Удалить выбранную модель"));
    connect(this->m_btnAddModel, &QPushButton::clicked, this, &AiSettingsDialog::onAddModel);
    connect(this->m_btnDelModel, &QPushButton::clicked, this, &AiSettingsDialog::onRemoveModel);
    // Переключение галочки модели сохраняем в m_settings немедленно.
    connect(this->m_modelList, &QListWidget::itemChanged, this, [this](QListWidgetItem *it) {
        if (this->m_loading || !it) return;
        AiProviderConfig &p = this->m_settings.provider(
            this->m_rbRemote->isChecked() ? QStringLiteral("remote")
                                          : QStringLiteral("local"));
        const QString name = it->data(Qt::UserRole).toString();
        if (it->checkState() == Qt::Checked) {
            if (!p.enabled.contains(name)) p.enabled << name;
        } else {
            p.enabled.removeAll(name);
        }
    });
    modelBtnRow->addWidget(this->m_btnAddModel, 0);
    modelBtnRow->addWidget(this->m_btnDelModel, 0);
    modelBtnRow->addStretch(1);
    modelsLay->addLayout(modelBtnRow);

    lay->addWidget(modelsBox, 1);

    connect(this->m_rbLocal,  &QRadioButton::toggled, this, &AiSettingsDialog::onProviderTypeChanged);
    connect(this->m_rbRemote, &QRadioButton::toggled, this, &AiSettingsDialog::onProviderTypeChanged);
    connect(this->m_providerName, &QLineEdit::textEdited, this, [this](const QString &t) {
        if (this->m_loading) return;
        this->m_settings.provider(this->m_rbRemote->isChecked() ? QStringLiteral("remote")
                                                                : QStringLiteral("local")).name = t;
    });
    connect(this->m_baseUrl, &QLineEdit::textEdited, this, [this](const QString &t) {
        if (this->m_loading) return;
        this->m_settings.provider(this->m_rbRemote->isChecked() ? QStringLiteral("remote")
                                                                : QStringLiteral("local")).baseUrl = t;
    });

    return page;
}

// ---------------------------------------------------------------------------
//  Страница 1 — Автоматический сбор контекста
// ---------------------------------------------------------------------------
QWidget *AiSettingsDialog::buildContextPage()
{
    auto *page = new QWidget(this);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(10, 6, 10, 6);
    lay->setSpacing(10);

    auto *head = new QLabel(QStringLiteral("Автоматический сбор контекста проекта"), page);
    head->setStyleSheet(QStringLiteral("QLabel { font-weight:600; font-size:12px; color:#0f172a; }"));
    lay->addWidget(head);

    auto *boxCtx = new QGroupBox(QStringLiteral("Что прикреплять к запросу"), page);
    auto *l1 = new QVBoxLayout(boxCtx);
    l1->setContentsMargins(10, 12, 10, 8);
    l1->setSpacing(6);
    this->m_cbAttachSelection = new QCheckBox(
        QStringLiteral("Прикреплять выделенный фрагмент кода (или файл целиком)"), boxCtx);
    this->m_cbSendDiagnostics = new QCheckBox(
        QStringLiteral("Передавать предупреждения анализатора Jedi"), boxCtx);
    this->m_cbReadLog = new QCheckBox(
        QStringLiteral("Разрешить чтение последнего лога из папки Logs"), boxCtx);
    l1->addWidget(this->m_cbAttachSelection);
    l1->addWidget(this->m_cbSendDiagnostics);
    l1->addWidget(this->m_cbReadLog);
    lay->addWidget(boxCtx);

    auto *boxLim = new QGroupBox(QStringLiteral("Ограничения и лимиты"), page);
    auto *f2 = new QFormLayout(boxLim);
    f2->setContentsMargins(10, 12, 10, 8);
    f2->setSpacing(8);
    this->m_spMaxTokens = new QSpinBox(boxLim);
    this->m_spMaxTokens->setRange(1024, 131072);
    this->m_spMaxTokens->setSingleStep(1024);
    this->m_spMaxTokens->setMaximumWidth(160);
    this->m_spMaxFileLines = new QSpinBox(boxLim);
    this->m_spMaxFileLines->setRange(50, 10000);
    this->m_spMaxFileLines->setSingleStep(50);
    this->m_spMaxFileLines->setMaximumWidth(160);
    f2->addRow(QStringLiteral("Лимит токенов контекста:"), this->m_spMaxTokens);
    f2->addRow(QStringLiteral("Макс. размер прикрепляемого файла (строк):"),
               this->m_spMaxFileLines);
    lay->addWidget(boxLim);

    auto *boxUi = new QGroupBox(QStringLiteral("Управление в чате"), page);
    auto *l3 = new QVBoxLayout(boxUi);
    l3->setContentsMargins(10, 12, 10, 8);
    l3->setSpacing(6);
    this->m_cbSendOnEnter = new QCheckBox(
        QStringLiteral("Отправлять по Enter (Shift+Enter — новая строка)"), boxUi);
    this->m_cbAutoScroll = new QCheckBox(
        QStringLiteral("Автопрокрутка ленты при потоковой генерации"), boxUi);
    this->m_cbCopyReplies = new QCheckBox(
        QStringLiteral("Кнопка «Копировать» у ответов агента"), boxUi);
    l3->addWidget(this->m_cbSendOnEnter);
    l3->addWidget(this->m_cbAutoScroll);
    l3->addWidget(this->m_cbCopyReplies);
    lay->addWidget(boxUi);

    // --- Автоприменение правок агентом ---
    auto *boxWrites = new QGroupBox(
        QStringLiteral("Правки файлов агентом (внешние модели)"), page);
    auto *l4 = new QVBoxLayout(boxWrites);
    l4->setContentsMargins(10, 12, 10, 8);
    l4->setSpacing(6);
    this->m_cbAutoApproveWrites = new QCheckBox(
        QStringLiteral("Разрешать агенту запись в файлы проекта автоматически "
                       "(только в режиме Build, только внутри проекта)"), boxWrites);
    auto *hint = new QLabel(
        QStringLiteral("В режиме Plan правки всегда отклоняются. Изменённые "
                       "файлы автоматически перезагружаются в открытых вкладках."),
        boxWrites);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral(
        "QLabel { color:#64748b; font-size:11px; font-family:'JetBrains Mono',monospace; }"));
    l4->addWidget(this->m_cbAutoApproveWrites);
    l4->addWidget(hint);
    lay->addWidget(boxWrites);

    lay->addStretch(1);
    return page;
}

// ---------------------------------------------------------------------------
//  Страница 2 — Шаблоны быстрых команд
// ---------------------------------------------------------------------------
QWidget *AiSettingsDialog::buildCommandsPage()
{
    auto *page = new QWidget(this);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(10, 6, 10, 6);
    lay->setSpacing(10);

    auto *head = new QLabel(QStringLiteral("Шаблоны для выпадающего списка «⚡ Команды»"), page);
    head->setStyleSheet(QStringLiteral("QLabel { font-weight:600; font-size:12px; color:#0f172a; }"));
    lay->addWidget(head);

    auto *split = new QSplitter(Qt::Horizontal, page);
    split->setChildrenCollapsible(false);

    // Слева — список команд.
    auto *leftBox = new QGroupBox(QStringLiteral("Список команд"), split);
    auto *leftLay = new QVBoxLayout(leftBox);
    leftLay->setContentsMargins(8, 12, 8, 8);
    leftLay->setSpacing(6);
    this->m_cmdList = new QListWidget(leftBox);
    this->m_cmdList->setObjectName(QStringLiteral("aiSetCommands"));
    leftLay->addWidget(this->m_cmdList, 1);

    auto *cmdBtnRow = new QHBoxLayout;
    cmdBtnRow->setSpacing(6);
    this->m_btnCmdNew = new QPushButton(QStringLiteral("+ Новая"), leftBox);
    this->m_btnCmdDel = new QPushButton(QStringLiteral("🗑"), leftBox);
    this->m_btnCmdDel->setFixedWidth(36);
    cmdBtnRow->addWidget(this->m_btnCmdNew, 0);
    cmdBtnRow->addWidget(this->m_btnCmdDel, 0);
    cmdBtnRow->addStretch(1);
    leftLay->addLayout(cmdBtnRow);

    // Справа — редактор шаблона.
    auto *rightBox = new QGroupBox(QStringLiteral("Редактор шаблона"), split);
    auto *rightLay = new QVBoxLayout(rightBox);
    rightLay->setContentsMargins(8, 12, 8, 8);
    rightLay->setSpacing(6);

    auto *nameLbl = new QLabel(QStringLiteral("Название в списке:"), rightBox);
    this->m_cmdName = new QLineEdit(rightBox);
    this->m_cmdName->setPlaceholderText(QStringLiteral("🔍  Найти баги"));

    auto *promptLbl = new QLabel(QStringLiteral("Текст промпта:"), rightBox);
    this->m_cmdPrompt = new QPlainTextEdit(rightBox);
    this->m_cmdPrompt->setPlaceholderText(
        QStringLiteral("Проанализируй код из {file_name} на баги и утечки памяти PyTorch.\n"
                       "Ошибки: {jedi_errors}\n\n{code}"));

    auto *varsHint = new QLabel(
        QStringLiteral("Переменные: {code}, {file_name}, {jedi_errors}"), rightBox);
    varsHint->setObjectName(QStringLiteral("aiSetHint"));

    rightLay->addWidget(nameLbl, 0);
    rightLay->addWidget(this->m_cmdName, 0);
    rightLay->addWidget(promptLbl, 0);
    rightLay->addWidget(this->m_cmdPrompt, 1);
    rightLay->addWidget(varsHint, 0);

    split->addWidget(leftBox);
    split->addWidget(rightBox);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({230, 420});
    lay->addWidget(split, 1);

    this->m_btnCmdReset = new QPushButton(
        QStringLiteral("Сбросить шаблоны по умолчанию"), page);
    auto *resetRow = new QHBoxLayout;
    resetRow->addWidget(this->m_btnCmdReset, 0);
    resetRow->addStretch(1);
    lay->addLayout(resetRow);

    // --- Логика вкладки ---
    connect(this->m_cmdList, &QListWidget::currentRowChanged,
            this, &AiSettingsDialog::onCommandSelectionChanged);

    connect(this->m_cmdName, &QLineEdit::textEdited, this, [this](const QString &t) {
        if (this->m_loading) return;
        const int row = this->m_cmdList->currentRow();
        if (row < 0 || row >= this->m_settings.commands.size()) return;
        this->m_settings.commands[row].name = t;
        if (QListWidgetItem *it = this->m_cmdList->item(row)) it->setText(t);
    });
    connect(this->m_cmdPrompt, &QPlainTextEdit::textChanged, this, [this]() {
        if (this->m_loading) return;
        const int row = this->m_cmdList->currentRow();
        if (row < 0 || row >= this->m_settings.commands.size()) return;
        this->m_settings.commands[row].prompt = this->m_cmdPrompt->toPlainText();
    });

    connect(this->m_btnCmdNew, &QPushButton::clicked, this, [this]() {
        this->m_settings.commands.append(
            AiQuickCommand{QStringLiteral("Новая команда"), QString()});
        this->m_loading = true;
        this->m_cmdList->addItem(QStringLiteral("Новая команда"));
        this->m_loading = false;
        this->m_cmdList->setCurrentRow(this->m_cmdList->count() - 1);
        this->m_cmdName->setFocus();
        this->m_cmdName->selectAll();
    });

    connect(this->m_btnCmdDel, &QPushButton::clicked, this, [this]() {
        const int row = this->m_cmdList->currentRow();
        if (row < 0 || row >= this->m_settings.commands.size()) return;
        this->m_settings.commands.removeAt(row);
        this->m_loading = true;
        delete this->m_cmdList->takeItem(row);
        this->m_loading = false;
        this->m_cmdList->setCurrentRow(qMin(row, this->m_cmdList->count() - 1));
        this->refreshCommandEditor();
    });

    connect(this->m_btnCmdReset, &QPushButton::clicked, this, [this]() {
        AiSettings defs;
        defs.applyDefaults();
        this->m_settings.commands = defs.commands;
        this->refreshCommandEditor();
    });

    return page;
}

// ---------------------------------------------------------------------------
//  Страница 3 — Генерация
// ---------------------------------------------------------------------------
QWidget *AiSettingsDialog::buildGenerationPage()
{
    auto *page = new QWidget(this);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(10, 6, 10, 6);
    lay->setSpacing(10);

    auto *head = new QLabel(QStringLiteral("Глобальный системный промпт (System Prompt)"), page);
    head->setStyleSheet(QStringLiteral("QLabel { font-weight:600; font-size:12px; color:#0f172a; }"));
    lay->addWidget(head);

    this->m_systemPrompt = new QPlainTextEdit(page);
    this->m_systemPrompt->setMinimumHeight(110);
    lay->addWidget(this->m_systemPrompt, 1);

    auto *params = new QGroupBox(QStringLiteral("Параметры запроса"), page);
    auto *f = new QFormLayout(params);
    f->setContentsMargins(10, 12, 10, 8);
    f->setSpacing(8);
    f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    // Температура: слайдер + спинбокс (синхронизированы через шаг 0.1).
    auto *tempRow = new QWidget(params);
    auto *tempLay = new QHBoxLayout(tempRow);
    tempLay->setContentsMargins(0, 0, 0, 0);
    tempLay->setSpacing(8);
    this->m_tempSlider = new QSlider(Qt::Horizontal, tempRow);
    this->m_tempSlider->setRange(0, 20);          // 0.0 .. 2.0 с шагом 0.1
    this->m_tempSlider->setMaximumWidth(220);
    this->m_tempSpin = new QDoubleSpinBox(tempRow);
    this->m_tempSpin->setRange(0.0, 2.0);
    this->m_tempSpin->setSingleStep(0.1);
    this->m_tempSpin->setDecimals(1);
    this->m_tempSpin->setMaximumWidth(80);
    tempLay->addWidget(this->m_tempSlider, 0);
    tempLay->addWidget(this->m_tempSpin, 0);
    tempLay->addStretch(1);
    f->addRow(QStringLiteral("Температура (Temperature):"), tempRow);

    connect(this->m_tempSlider, &QSlider::valueChanged, this, [this](int v) {
        if (this->m_loading) return;
        this->m_loading = true;
        this->m_tempSpin->setValue(v / 10.0);
        this->m_loading = false;
        this->m_settings.temperature = v / 10.0;
    });
    connect(this->m_tempSpin, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        if (this->m_loading) return;
        this->m_loading = true;
        this->m_tempSlider->setValue(qRound(v * 10.0));
        this->m_loading = false;
        this->m_settings.temperature = v;
    });

    this->m_spLocalTimeout = new QSpinBox(params);
    this->m_spLocalTimeout->setRange(5, 600);
    this->m_spLocalTimeout->setSuffix(QStringLiteral(" сек"));
    this->m_spLocalTimeout->setMaximumWidth(120);
    this->m_spRemoteTimeout = new QSpinBox(params);
    this->m_spRemoteTimeout->setRange(5, 600);
    this->m_spRemoteTimeout->setSuffix(QStringLiteral(" сек"));
    this->m_spRemoteTimeout->setMaximumWidth(120);
    f->addRow(QStringLiteral("Таймаут локальной модели:"), this->m_spLocalTimeout);
    f->addRow(QStringLiteral("Таймаут внешнего API:"), this->m_spRemoteTimeout);

    this->m_cbStream = new QCheckBox(
        QStringLiteral("Включён (SSE — потоковая передача токенов)"), params);
    f->addRow(QStringLiteral("Потоковый вывод (Stream):"), this->m_cbStream);

    lay->addWidget(params);

    connect(this->m_spLocalTimeout, &QSpinBox::valueChanged, this, [this](int v) {
        if (!this->m_loading) this->m_settings.localTimeout = v;
    });
    connect(this->m_spRemoteTimeout, &QSpinBox::valueChanged, this, [this](int v) {
        if (!this->m_loading) this->m_settings.remoteTimeout = v;
    });
    connect(this->m_cbStream, &QCheckBox::toggled, this, [this](bool on) {
        if (!this->m_loading) this->m_settings.stream = on;
    });
    connect(this->m_systemPrompt, &QPlainTextEdit::textChanged, this, [this]() {
        if (!this->m_loading) this->m_settings.systemPrompt = this->m_systemPrompt->toPlainText();
    });

    return page;
}

// ---------------------------------------------------------------------------
//  Загрузка модели в UI
// ---------------------------------------------------------------------------
void AiSettingsDialog::loadIntoUi()
{
    this->m_loading = true;

    const bool remote = (this->m_settings.activeProvider == QLatin1String("remote"));
    this->m_rbRemote->setChecked(remote);
    this->m_rbLocal->setChecked(!remote);

    // Контекст
    this->m_cbAttachSelection->setChecked(this->m_settings.attachSelection);
    this->m_cbSendDiagnostics->setChecked(this->m_settings.sendDiagnostics);
    this->m_cbReadLog->setChecked(this->m_settings.readLog);
    this->m_spMaxTokens->setValue(this->m_settings.maxTokens);
    this->m_spMaxFileLines->setValue(this->m_settings.maxFileLines);
    this->m_cbSendOnEnter->setChecked(this->m_settings.sendOnEnter);
    this->m_cbAutoScroll->setChecked(this->m_settings.autoScroll);
    this->m_cbCopyReplies->setChecked(this->m_settings.copyAssistantReplies);
    this->m_cbAutoApproveWrites->setChecked(this->m_settings.autoApproveWrites);

    // Генерация
    this->m_systemPrompt->setPlainText(this->m_settings.systemPrompt);
    this->m_tempSpin->setValue(this->m_settings.temperature);
    this->m_tempSlider->setValue(qRound(this->m_settings.temperature * 10.0));
    this->m_spLocalTimeout->setValue(this->m_settings.localTimeout);
    this->m_spRemoteTimeout->setValue(this->m_settings.remoteTimeout);
    this->m_cbStream->setChecked(this->m_settings.stream);

    this->m_loading = false;

    // Провайдер-зависимые поля и списки.
    this->refreshProviderFieldStates();
    this->refreshModelList();
    this->refreshSecretStatus();
    this->refreshCommandEditor();
}

// ---------------------------------------------------------------------------
//  Сохранение UI → модель перед записью
// ---------------------------------------------------------------------------
void AiSettingsDialog::applyToModel()
{
    this->m_settings.activeProvider = this->m_rbRemote->isChecked()
                                      ? QStringLiteral("remote") : QStringLiteral("local");

    this->m_settings.attachSelection = this->m_cbAttachSelection->isChecked();
    this->m_settings.sendDiagnostics = this->m_cbSendDiagnostics->isChecked();
    this->m_settings.readLog         = this->m_cbReadLog->isChecked();
    this->m_settings.maxTokens       = this->m_spMaxTokens->value();
    this->m_settings.maxFileLines    = this->m_spMaxFileLines->value();
    this->m_settings.sendOnEnter     = this->m_cbSendOnEnter->isChecked();
    this->m_settings.autoScroll      = this->m_cbAutoScroll->isChecked();
    this->m_settings.copyAssistantReplies = this->m_cbCopyReplies->isChecked();
    this->m_settings.autoApproveWrites    = this->m_cbAutoApproveWrites->isChecked();

    this->m_settings.systemPrompt  = this->m_systemPrompt->toPlainText();
    this->m_settings.temperature   = this->m_tempSpin->value();
    this->m_settings.localTimeout  = this->m_spLocalTimeout->value();
    this->m_settings.remoteTimeout = this->m_spRemoteTimeout->value();
    this->m_settings.stream        = this->m_cbStream->isChecked();
}

// ---------------------------------------------------------------------------
//  Провайдер-зависимые поля
// ---------------------------------------------------------------------------
void AiSettingsDialog::onProviderTypeChanged()
{
    if (this->m_loading) return;
    this->m_settings.activeProvider = this->m_rbRemote->isChecked()
                                      ? QStringLiteral("remote") : QStringLiteral("local");
    this->refreshProviderFieldStates();
    this->refreshModelList();
    this->refreshSecretStatus();
}

void AiSettingsDialog::refreshProviderFieldStates()
{
    const bool remote = this->m_rbRemote->isChecked();
    const AiProviderConfig &p = this->m_settings.provider(
        remote ? QStringLiteral("remote") : QStringLiteral("local"));

    const bool prevLoading = this->m_loading;
    this->m_loading = true;
    this->m_providerName->setText(p.name);
    this->m_baseUrl->setText(p.baseUrl);
    this->m_loading = prevLoading;

    // Для локального сервера API-ключ не нужен.
    this->m_apiKey->setEnabled(remote);
    this->m_btnEye->setEnabled(remote);
    this->m_btnSaveKey->setEnabled(remote);
    this->m_apiKey->setToolTip(remote
        ? QStringLiteral("Ключ хранится системно (secret-tool) и не пишется в файл")
        : QStringLiteral("Локальному серверу ключ не нужен"));
}

void AiSettingsDialog::refreshSecretStatus()
{
    const bool remote = this->m_rbRemote->isChecked();
    if (!remote) {
        this->m_secretStatus->setText(
            QStringLiteral("Локальный сервер: API-ключ не требуется"));
        this->m_secretStatus->setStyleSheet(QStringLiteral("QLabel { color:#64748b; font-size:11px; }"));
        return;
    }
    if (AiSecrets::hasSecret()) {
        this->m_secretStatus->setText(QStringLiteral("🔒 Ключ сохранён в системном хранилище"));
        this->m_secretStatus->setStyleSheet(QStringLiteral("QLabel { color:#047a15; font-size:11px; }"));
    } else {
        this->m_secretStatus->setText(QStringLiteral("⚠ Ключ не сохранён"));
        this->m_secretStatus->setStyleSheet(QStringLiteral("QLabel { color:#b45309; font-size:11px; }"));
    }
}

// ---------------------------------------------------------------------------
//  Список моделей
// ---------------------------------------------------------------------------
void AiSettingsDialog::refreshModelList()
{
    if (!this->m_modelList) return;
    const AiProviderConfig &p = this->m_settings.provider(
        this->m_rbRemote->isChecked() ? QStringLiteral("remote") : QStringLiteral("local"));

    const bool prevLoading = this->m_loading;
    this->m_loading = true;
    this->m_modelList->clear();
    for (const QString &m : p.models) {
        auto *it = new QListWidgetItem(m, this->m_modelList);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setData(Qt::UserRole, m);
        it->setCheckState(p.enabled.contains(m) ? Qt::Checked : Qt::Unchecked);
        if (m.contains(QLatin1String("embed"), Qt::CaseInsensitive))
            it->setToolTip(QStringLiteral("Embedding-модель (не для чата)"));
    }
    this->m_loading = prevLoading;
}

void AiSettingsDialog::onAddModel()
{
    AiProviderConfig &p = this->m_settings.provider(
        this->m_rbRemote->isChecked() ? QStringLiteral("remote") : QStringLiteral("local"));

    bool ok = false;
    const QString name = QInputDialog::getText(
        this, QStringLiteral("Новая модель"), QStringLiteral("Имя модели:"),
        QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    if (p.models.contains(name)) return;

    p.models << name;
    p.enabled << name;
    this->refreshModelList();

    // Выделяем только что добавленную.
    for (int i = 0; i < this->m_modelList->count(); ++i) {
        if (this->m_modelList->item(i)->data(Qt::UserRole).toString() == name) {
            this->m_modelList->setCurrentRow(i);
            break;
        }
    }
}

void AiSettingsDialog::onRemoveModel()
{
    const int row = this->m_modelList->currentRow();
    if (row < 0) return;
    QListWidgetItem *it = this->m_modelList->item(row);
    if (!it) return;
    const QString name = it->data(Qt::UserRole).toString();

    AiProviderConfig &p = this->m_settings.provider(
        this->m_rbRemote->isChecked() ? QStringLiteral("remote") : QStringLiteral("local"));
    p.models.removeAll(name);
    p.enabled.removeAll(name);

    this->m_loading = true;
    delete this->m_modelList->takeItem(row);
    this->m_loading = false;
}

void AiSettingsDialog::onCheckModels()
{
    const bool remote = this->m_rbRemote->isChecked();
    if (this->m_baseUrl->text().trimmed().isEmpty()) {
        this->m_checkStatus->setText(QStringLiteral("⚠ Укажите Base URL"));
        this->m_checkStatus->setStyleSheet(
            QStringLiteral("QLabel { color:#b45309; font-size:11px; }"));
        return;
    }
    static const QRegularExpression urlRe(
        QStringLiteral("^https?://[^\\s/]+.*$"),
        QRegularExpression::CaseInsensitiveOption);
    if (!urlRe.match(this->m_baseUrl->text().trimmed()).hasMatch()) {
        this->m_checkStatus->setText(QStringLiteral("⚠ Некорректный Base URL"));
        this->m_checkStatus->setStyleSheet(
            QStringLiteral("QLabel { color:#ef4444; font-size:11px; }"));
        return;
    }

    if (remote && !AiSecrets::hasSecret()) {
        this->m_checkStatus->setText(
            QStringLiteral("● Внешний API: сохраните ключ для проверки"));
        this->m_checkStatus->setStyleSheet(
            QStringLiteral("QLabel { color:#b45309; font-size:11px; }"));
        return;
    }

    // Сетевой ping и реальный список моделей — следующим шагом (провайдеры).
    const int cnt = this->m_settings.provider(remote ? QStringLiteral("remote")
                                                     : QStringLiteral("local")).models.size();
    this->m_checkStatus->setText(
        QStringLiteral("● %1 — проверка подключения на следующем шаге (моделей: %2)")
            .arg(remote ? QStringLiteral("Внешний API") : QStringLiteral("Локальный сервер"))
            .arg(cnt));
    this->m_checkStatus->setStyleSheet(
        QStringLiteral("QLabel { color:#047a15; font-size:11px; }"));
}

// ---------------------------------------------------------------------------
//  Шаблоны команд
// ---------------------------------------------------------------------------
void AiSettingsDialog::refreshCommandEditor()
{
    const bool prevLoading = this->m_loading;
    this->m_loading = true;

    const int keepRow = this->m_cmdList->currentRow();
    this->m_cmdList->clear();
    for (const AiQuickCommand &c : this->m_settings.commands)
        this->m_cmdList->addItem(c.name);

    this->m_loading = prevLoading;

    if (this->m_cmdList->count() > 0) {
        this->m_cmdList->setCurrentRow(qBound(0, keepRow, this->m_cmdList->count() - 1));
        this->onCommandSelectionChanged();
    } else {
        this->m_cmdName->clear();
        this->m_cmdPrompt->clear();
        this->m_cmdName->setEnabled(false);
        this->m_cmdPrompt->setEnabled(false);
    }
}

void AiSettingsDialog::onCommandSelectionChanged()
{
    const int row = this->m_cmdList->currentRow();
    const bool valid = (row >= 0 && row < this->m_settings.commands.size());

    this->m_cmdName->setEnabled(valid);
    this->m_cmdPrompt->setEnabled(valid);
    this->m_btnCmdDel->setEnabled(valid);

    if (!valid) {
        this->m_loading = true;
        this->m_cmdName->clear();
        this->m_cmdPrompt->clear();
        this->m_loading = false;
        return;
    }

    const bool prevLoading = this->m_loading;
    this->m_loading = true;
    this->m_cmdName->setText(this->m_settings.commands[row].name);
    this->m_cmdPrompt->setPlainText(this->m_settings.commands[row].prompt);
    this->m_loading = prevLoading;
}

// ---------------------------------------------------------------------------
//  Сохранение
// ---------------------------------------------------------------------------
void AiSettingsDialog::onSaveClicked()
{
    this->applyToModel();

    // Валидация для внешнего провайдера.
    if (this->m_rbRemote->isChecked()) {
        const QString url = this->m_settings.remote.baseUrl.trimmed();
        static const QRegularExpression urlRe(
            QStringLiteral("^https?://[^\\s/]+.*$"),
            QRegularExpression::CaseInsensitiveOption);
        if (url.isEmpty() || !urlRe.match(url).hasMatch()) {
            this->m_listWidget->setCurrentRow(0);
            this->m_checkStatus->setText(
                QStringLiteral("⚠ Для внешнего API укажите корректный Base URL"));
            this->m_checkStatus->setStyleSheet(
                QStringLiteral("QLabel { color:#ef4444; font-size:11px; }"));
            this->m_baseUrl->setFocus();
            return;
        }
    } else {
        if (this->m_settings.local.baseUrl.trimmed().isEmpty())
            this->m_settings.local.baseUrl = QStringLiteral("http://localhost:11434/v1");
    }

    if (!this->m_settings.save(this->m_settingsPath)) {
        this->m_checkStatus->setText(QStringLiteral("⚠ Не удалось записать файл настроек"));
        this->m_checkStatus->setStyleSheet(
            QStringLiteral("QLabel { color:#ef4444; font-size:11px; }"));
        return;
    }

    // Ключ — в системное хранилище (если он введён в поле).
    if (this->m_rbRemote->isChecked() && !this->m_apiKey->text().trimmed().isEmpty()) {
        AiSecrets::store(this->m_apiKey->text().trimmed(), AiSecrets::defaultUser());
        this->m_apiKey->clear();       // секрет не держим в виджете после записи
    }

    this->accept();
}
