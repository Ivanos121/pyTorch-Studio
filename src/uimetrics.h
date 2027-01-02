// uimetrics.h
#ifndef UIMETRICS_H
#define UIMETRICS_H

// =========================================================================
// Единая метрика органов управления (светлая тема, макет 2.png).
//
// Раньше высота «плавала»: комбобокс ~24px, иконки-кнопки по тексту (~22),
// кнопки меню по паддингу (26–28), пилюли по fontMetrics+6. В одном ряду
// это читалось как вертикальная «пила».
//
// Теперь высота ФИКСИРОВАННАЯ (26 px), ширина — по тексту + поле. Хелперы
// общие для карточки ячейки, панели блокнота и общего заголовка окна.
// =========================================================================

#include <QFontMetrics>
#include <QLabel>
#include <QSizePolicy>
#include <QToolButton>
#include <QWidget>

namespace UiMetrics {

// Высота всех кнопок, комбобоксов и пилюль. Фиксированная, как договорено.
constexpr int kControlHeight = 26;

// Радиус «таблетки» для квадратной кнопки: половина стороны. Bolt-radius
// больше стороны Qt не обрезает — рисует КВАДРАТ (так и было: 15px при
// стороне 26px давало прямые углы). Одно значение на всё приложение,
// чтобы кнопки не расходились по форме.
constexpr int kSquareRadius = kControlHeight / 2;

// Зазор между органами управления в строке. Раньше он был 8 px, и вместе
// с содержимым ряд 2 не влезал в окно 1280 px: пилюли теряли подпись.
constexpr int kRowSpacing = 6;

// Горизонтальный отступ текста внутри «плоской» кнопки.
constexpr int kChipPadding = 11;

// Ширина кнопки под её подпись: текст + поле с двух сторон (минимум — чтобы
// одноместная иконка не схлопнулась в точку).
inline int chipWidth(const QFontMetrics &fm, const QString &text)
{
    return fm.horizontalAdvance(text) + 2 * kChipPadding;
}

// Готовая «плашка» — плоская кнопка меню без индикатора: рамка, скругление,
// строго одна высота, ширина под подпись. Используется для «Отображение»,
// «Тесты», «+ Ячейка», «Код · …», «Диагностика», фильтра.
inline QToolButton *makeChipButton(const QString &text, QWidget *parent,
                                   const QString &objectName = QString())
{
    auto *btn = new QToolButton(parent);
    if (!objectName.isEmpty())
        btn->setObjectName(objectName);
    btn->setText(text);
    btn->setToolTip(text);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setPopupMode(QToolButton::InstantPopup);
    btn->setFixedHeight(kControlHeight);
    btn->setMinimumWidth(chipWidth(btn->fontMetrics(), text));
    btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    btn->setStyleSheet(QStringLiteral(
        "QToolButton { border:1px solid #dadce0; border-radius:8px;"
        " padding:0px; background:#ffffff; color:#3c4043;"
        " font-size:12px; }"
        "QToolButton:hover { background:#f8f9fa; }"
        "QToolButton:disabled { color:#9aa0a6; border-color:#e4e7eb; }"
        // Индикатор рисуется ВНУТРИ кнопки и наезжает на текст при
        // фиксированной ширине — вместо него ставим «▾» в подписи.
        "QToolButton::menu-indicator { image:none; width:0px; }"));
    return btn;
}

// Плашка с текстом слева и «▾» справа (кнопки меню в ряду 1: «Отображение»,
// «Тесты»). Индикатор меню QToolButton наезжает на текст, поэтому стрелка —
// часть подписи: текст и «▾» в одной строке, стрелка у правого края.
inline QToolButton *makeMenuChip(const QString &text, QWidget *parent,
                                 const QString &objectName = QString())
{
    auto *btn = new QToolButton(parent);
    if (!objectName.isEmpty())
        btn->setObjectName(objectName);
    btn->setText(QStringLiteral("%1 \u25BE").arg(text));   // « ▾»
    btn->setToolTip(text);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setPopupMode(QToolButton::InstantPopup);
    btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
    btn->setFixedHeight(kControlHeight);
    btn->setFixedWidth(chipWidth(btn->fontMetrics(), btn->text()) + 6);
    btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    btn->setStyleSheet(QStringLiteral(
        "QToolButton { border:1px solid #dadce0; border-radius:8px;"
        " padding:0px 2px; background:#ffffff; color:#3c4043;"
        " font-size:12px; }"
        "QToolButton:hover { background:#f8f9fa; }"
        "QToolButton:disabled { color:#9aa0a6; border-color:#e4e7eb; }"
        "QToolButton::menu-indicator { image:none; width:0px; }"));
    return btn;
}

// Обновить подпись «плашки» и её ширину (текст меняется: «Все (10)»).
inline void setChipText(QToolButton *btn, const QString &text)
{
    if (!btn)
        return;
    btn->setText(text);
    btn->setMinimumWidth(chipWidth(btn->fontMetrics(), text));
}

// Пилюля-счётчик: строго одна высота, ширина по тексту.
inline QLabel *makePill(const QString &bg, const QString &border,
                        const QString &fg, QWidget *parent,
                        const QString &objectName = QString())
{
    auto *lbl = new QLabel(parent);
    if (!objectName.isEmpty())
        lbl->setObjectName(objectName);
    lbl->setFixedHeight(kControlHeight);
    lbl->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    lbl->setAlignment(Qt::AlignCenter);
    lbl->setStyleSheet(QStringLiteral(
        "QLabel { border:1px solid %1; border-radius:13px; padding:0px 10px;"
        " background:%2; color:%3; font-size:11px; }").arg(border, bg, fg));
    return lbl;
}

// Перекрасить пилюлю (красная ошибка / жёлтое предупреждение / серая «ноль»).
inline void restylePill(QLabel *lbl, const QString &bg, const QString &border,
                        const QString &fg)
{
    if (!lbl)
        return;
    lbl->setStyleSheet(QStringLiteral(
        "QLabel { border:1px solid %1; border-radius:13px; padding:0px 10px;"
        " background:%2; color:%3; font-size:11px; }").arg(border, bg, fg));
}

// Палитра пилюль (одна на всё приложение: шапка карточки, ряд 2, плашка).
namespace Palette {
constexpr const char *kErrorBg     = "#fdecea";
constexpr const char *kErrorBorder = "#f5c6c2";
constexpr const char *kErrorFg     = "#a50e0e";
constexpr const char *kWarnBg      = "#fef7e0";
constexpr const char *kWarnBorder  = "#f3d9a4";
constexpr const char *kWarnFg      = "#8a6d00";
constexpr const char *kHintBg      = "#e8f0fe";
constexpr const char *kHintBorder  = "#c6dafc";
constexpr const char *kHintFg      = "#1a56b8";
// Информация (уровень 3) и подсказка (уровень 4): те же цвета, что у волн
// в редакторе (LspDiagnostics::waveColor), иначе одна диагностика выглядела
// бы синей в коде и голубой в плашке.
constexpr const char *kInfoBg      = "#e8f0fe";
constexpr const char *kInfoBorder  = "#c6dafc";
constexpr const char *kInfoFg      = "#1a56b8";
constexpr const char *kTipBg       = "#f1f3f4";
constexpr const char *kTipBorder   = "#dadce0";
constexpr const char *kTipFg       = "#5f6368";
// Успех. Единственный зелёный в интерфейсе блокнота: «тесты прошли».
// Остальные уровни — красно-жёлто-сине-серые; зелёный сознательно держим
// за одним смыслом, чтобы «всё прошло» нельзя было спутать ни с чем.
constexpr const char *kOkBg        = "#e6f4ea";
constexpr const char *kOkBorder    = "#a8d5b5";
constexpr const char *kOkFg        = "#137333";
constexpr const char *kZeroBg      = "#f1f3f4";
constexpr const char *kZeroBorder  = "#e4e7eb";
constexpr const char *kZeroFg      = "#9aa0a6";
} // namespace Palette

} // namespace UiMetrics

#endif // UIMETRICS_H
