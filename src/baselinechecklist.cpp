// baselinechecklist.cpp
#include "baselinechecklist.h"

#include <QCheckBox>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace {

// Пункты строго из tests/codeeditor_baseline.md. Формулировка оставлена
// краткой: «что нажать» — в подсказке под пунктом.
const struct {
    int number;
    const char *text;
    const char *howTo;
} kBaselineItems[] = {
    { 1, "Открытие файла",
      "Двойной клик в дереве: открылась страница, заголовок = имя файла, курсор в начале" },
    { 2, "Подсветка синтаксиса",
      "def/class/import окрашены, строки и комментарии отличаются по цвету" },
    { 3, "Номера строк",
      "Сквозная нумерация 1..N, ширина жёлоба под 4+ разряда" },
    { 4, "Фолдинг",
      "Клик по [-] у def/class сворачивает блок в {...}" },
    { 5, "Миникарта",
      "Справа узкая миникарта, клик по ней прокручивает код" },
    { 6, "Плашка ошибок",
      "Кнопка «Вставить ошибку» ниже → через ~1 с волна + плашка в заголовке" },
    { 7, "Hover-подсказка",
      "Навести на json.load — всплывает документация" },
    { 8, "Автодополнение",
      "Набрать json. → список методов" },
    { 9, "Переход к определению",
      "Ctrl+клик по Collector → переход к class Collector" },
    { 10, "Быстрое комментирование",
      "Ctrl+/ комментирует, повторно — раскомментирует" },
    { 11, "Undo/Redo текста",
      "Ctrl+Z / Ctrl+Shift+Z откатывают ровно один шаг" },
    { 12, "Масштаб шрифта",
      "Ctrl+колесо меняет размер текста" },
    { 13, "Прокрутка колесом",
      "Обычное колесо прокручивает файл" },
    { 14, "Поиск",
      "Ctrl+F 'def' → подсветка совпадений и переход" },
    { 15, "Сохранение",
      "Ctrl+S → файл обновлён, '*' в заголовке исчез" },
    { 16, "Список открытых",
      "Файл присутствует в списке открытых документов" },
    { 17, "Статусбар",
      "'Стр X, Кол Y' меняется при перемещении курсора" },
    { 18, "Сплит-режим",
      "Диагностика видна в обеих панелях при разделённом редакторе" },
    { 19, "Автодополнение по Ctrl+L",
      "Ctrl+L открывает подсказку без ввода символа" },
    { 20, "Закрытие файла",
      "Страница закрыта и исчезла из списка открытых" },
};

} // namespace

BaselineChecklist::BaselineChecklist(const QString &path, QWidget *parent)
    : QDialog(parent)
    , m_path(path)
{
    setWindowTitle(tr("Приёмка .py-режима — %1").arg(QFileInfo(path).fileName()));
    setMinimumSize(620, 640);
    buildUi();
}

void BaselineChecklist::buildUi()
{
    auto *root = new QVBoxLayout(this);

    auto *head = new QLabel(tr("<b>Гейт регрессии:</b> %1").arg(m_path), this);
    head->setWordWrap(true);
    head->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(head);

    m_progress = new QLabel(this);
    m_progress->setStyleSheet(QStringLiteral("color:#5f6368;"));
    root->addWidget(m_progress);

    // Список пунктов — в прокрутке: 20 пунктов с подсказками не влезают.
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto *listHost = new QWidget(scroll);
    m_listLayout = new QVBoxLayout(listHost);
    m_listLayout->setContentsMargins(2, 2, 8, 2);
    m_listLayout->setSpacing(8);

    for (const auto &item : kBaselineItems) {
        auto *box = new QCheckBox(QStringLiteral("%1. %2")
                                      .arg(item.number)
                                      .arg(QString::fromUtf8(item.text)),
                                  listHost);
        box->setToolTip(QString::fromUtf8(item.howTo));
        auto *hint = new QLabel(QString::fromUtf8(item.howTo), listHost);
        hint->setWordWrap(true);
        hint->setStyleSheet(QStringLiteral("color:#5f6368; font-size:11px; margin-left:26px;"));

        // Галочка = «проверено и работает»; провалы пишутся в лог ниже.
        connect(box, &QCheckBox::toggled, this, [this]() { updateProgress(); });

        m_listLayout->addWidget(box);
        m_listLayout->addWidget(hint);
        m_boxes.append(box);
    }
    m_listLayout->addStretch(1);
    scroll->setWidget(listHost);
    root->addWidget(scroll, 1);

    // Действия
    auto *actions = new QHBoxLayout();
    auto *inject = new QPushButton(tr("Вставить ошибку (п. 6)"), this);
    inject->setToolTip(tr("Вставит 'import' без модуля в активный редактор — "
                          "через секунду должна появиться диагностика"));
    connect(inject, &QPushButton::clicked, this,
            [this]() { emit injectBrokenImportRequested(m_path); });

    auto *reopen = new QPushButton(tr("Переоткрыть файл"), this);
    connect(reopen, &QPushButton::clicked, this,
            [this]() { emit reopenFileRequested(m_path); });

    auto *close = new QPushButton(tr("Закрыть"), this);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);

    actions->addWidget(inject);
    actions->addWidget(reopen);
    actions->addStretch(1);
    actions->addWidget(close);
    root->addLayout(actions);

    // Лог: что именно сломалось — пишем руками, чтобы был след.
    m_log = new QPlainTextEdit(this);
    m_log->setPlaceholderText(tr("Заметки по провалам (что именно не так)…"));
    m_log->setMaximumHeight(80);
    root->addWidget(m_log);

    updateProgress();
}

void BaselineChecklist::updateProgress()
{
    const int done = checkedCount();
    const int total = totalCount();
    m_progress->setText(tr("Пройдено %1 из %2%3")
                            .arg(done).arg(total)
                            .arg(done == total ? tr(" — гейт пройден") : QString()));
    m_progress->setStyleSheet(done == total
                                  ? QStringLiteral("color:#188038; font-weight:600;")
                                  : QStringLiteral("color:#5f6368;"));
}

int BaselineChecklist::checkedCount() const
{
    int n = 0;
    for (const QCheckBox *b : m_boxes)
        n += b->isChecked() ? 1 : 0;
    return n;
}

int BaselineChecklist::totalCount() const
{
    return m_boxes.size();
}
