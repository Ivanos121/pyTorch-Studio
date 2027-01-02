// tabsearchfield.cpp
#include "tabsearchfield.h"

#include <QAction>
#include <QApplication>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPen>
#include <QPolygonF>
#include <QStyle>

namespace {

// Высота поля внутри строки меню: kMenuBarH(26) - 3 сверху - 3 снизу.
constexpr int kFieldHeight = 20;
// Ширина: 240 px согласована с заказчиком под три кнопки внутри поля.
// Текст занимает ~168 px — dma_buffer_size влезает, длинные запросы
// прокручиваются внутри поля.
constexpr int kFieldWidth = 240;

// Радиус скругления = половина высоты: края получаются строго
// полукруглыми («таблетка»), а не сглаженными уголками.
constexpr int kCornerRadius = kFieldHeight / 2;

// Общий цвет штриха всех трёх иконок.
const QColor kIconInk(0x64, 0x74, 0x8b);

// Масштабы, под которые рисуем каждую иконку: QIcon выберет нужный
// под текущий DPI/размер кнопки.
const QList<int> kIconSizes = {16, 20, 24, 32};

// Каркас рисования: создаёт прозрачный QPixmap нужного размера и настроенный
// QPainter с антиалиасингом. Возвращает painter через out-параметр.
QPixmap newIconCanvas(int size, QPainter &painter)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    painter.begin(&pm);
    painter.setRenderHint(QPainter::Antialiasing, true);
    return pm;
}

// Лупа.
QIcon makeMagnifierIcon()
{
    QIcon icon;
    for (int size : kIconSizes) {
        QPainter p;
        QPixmap pm = newIconCanvas(size, p);

        const qreal c = size / 2.0;
        const qreal r = size * 0.30;            // радиус стекла
        const qreal w = qMax(1.2, size * 0.09); // толщина линии

        p.setPen(QPen(kIconInk, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawEllipse(QPointF(c, c), r, r);

        // Ручка — под 45° вправо-вниз.
        p.drawLine(QPointF(c + r * 0.72, c + r * 0.72),
                   QPointF(size * 0.86, size * 0.86));
        p.end();

        icon.addPixmap(pm);
    }
    return icon;
}

// Речевой пузырь (ИИ-чат): скруглённое облачко с хвостиком слева внизу.
QIcon makeChatIcon()
{
    QIcon icon;
    for (int size : kIconSizes) {
        QPainter p;
        QPixmap pm = newIconCanvas(size, p);

        const qreal w = qMax(1.1, size * 0.085);
        p.setPen(QPen(kIconInk, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

        const QRectF body(size * 0.13, size * 0.17,
                          size * 0.74, size * 0.56);

        QPainterPath bubble;
        bubble.addRoundedRect(body, size * 0.22, size * 0.22);

        // Хвостик: треугольник из нижнего левого угла облачка вниз.
        QPainterPath tail;
        tail.moveTo(body.left() + body.width() * 0.18, body.bottom());
        tail.lineTo(body.left() + body.width() * 0.18, body.bottom() + size * 0.16);
        tail.lineTo(body.left() + body.width() * 0.44, body.bottom());
        tail.closeSubpath();

        p.drawPath(bubble.united(tail));

        // Три точки «печатает…» внутри облачка.
        p.setPen(Qt::NoPen);
        p.setBrush(kIconInk);
        const qreal dot = qMax(1.0, size * 0.075);
        const qreal cy = body.center().y();
        for (int i = -1; i <= 1; ++i)
            p.drawEllipse(QPointF(body.center().x() + i * size * 0.16, cy), dot, dot);
        p.end();

        icon.addPixmap(pm);
    }
    return icon;
}

// Игральный кубик («Мне повезёт»): скруглённый квадрат со скруглёнными
// углами и пятью точками.
QIcon makeDiceIcon()
{
    QIcon icon;
    for (int size : kIconSizes) {
        QPainter p;
        QPixmap pm = newIconCanvas(size, p);

        const qreal w = qMax(1.1, size * 0.085);
        p.setPen(QPen(kIconInk, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        const QRectF body(size * 0.14, size * 0.14, size * 0.72, size * 0.72);
        p.drawRoundedRect(body, size * 0.18, size * 0.18);

        // Пять точек — классическая «пятёрка».
        p.setPen(Qt::NoPen);
        p.setBrush(kIconInk);
        const qreal dot = qMax(0.9, size * 0.065);
        const qreal x0 = body.left() + body.width() * 0.24;
        const qreal x1 = body.center().x();
        const qreal x2 = body.left() + body.width() * 0.76;
        const qreal y0 = body.top() + body.height() * 0.24;
        const qreal y1 = body.center().y();
        const qreal y2 = body.top() + body.height() * 0.76;
        for (const QPointF &pt : {QPointF(x0, y0), QPointF(x2, y0),
                                  QPointF(x1, y1),
                                  QPointF(x0, y2), QPointF(x2, y2)}) {
            p.drawEllipse(pt, dot, dot);
        }
        p.end();

        icon.addPixmap(pm);
    }
    return icon;
}

} // namespace

TabSearchField::TabSearchField(QWidget *parent)
    : QLineEdit(parent)
{
    setObjectName(QStringLiteral("tabSearchField"));
    setPlaceholderText(QStringLiteral("Поиск по проекту…"));
    setToolTip(QStringLiteral("Поиск по проекту (Ctrl+Shift+F)\n"
                              "Enter — найти, Esc — вернуть фокус в редактор"));
    // Крестик очистки выключен: справа уже три кнопки, четвёртый значок
    // сделал бы поле нечитаемым. Запрос очищается выделением и Delete.
    setClearButtonEnabled(false);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    // Шрифт задаём явно: приложение стартует с глобальным Liberation Mono
    // 10pt (main.cpp), и при нём QLineEdit требует по высоте больше 20px —
    // стиль растягивал поле до 32px, и оно вылезало за строку меню (26px).
    // Свой компактный шрифт делает высоту 20px физически достаточной.
    QFont fieldFont = QApplication::font();
    fieldFont.setPointSizeF(8.5);
    fieldFont.setStyleHint(QFont::SansSerif);
    fieldFont.setStyleStrategy(QFont::PreferAntialias);
    setFont(fieldFont);

    // --- Кнопки ВНУТРИ поля, справа -------------------------------------
    // Значки рисуем сами, а не берём QIcon::fromTheme: без установленной
    // темы (offscreen, минимальные DE) иконка подменяется случайной
    // заглушкой и поле выглядит непонятно.
    //
    // ВАЖНО о порядке: addAction(..., TrailingPosition) вставляет каждое
    // новое действие ЛЕВЕЕ предыдущих. Чтобы визуально получилось
    // [текст] [⌕] [💬] [🎲], добавляем в ОБРАТНОМ порядке: кубик, чат, лупа.

    // 3. Кубик — «Мне повезёт»: документация по контексту.
    m_luckyAction = addAction(makeDiceIcon(), QLineEdit::TrailingPosition);
    m_luckyAction->setToolTip(QStringLiteral("Мне повезёт: открыть документацию\n"
                                             "по слову под курсором или по запросу"));
    m_luckyAction->setObjectName(QStringLiteral("tabSearchLuckyAction"));

    // 2. Чат — ИИ-ассистент.
    m_chatAction = addAction(makeChatIcon(), QLineEdit::TrailingPosition);
    m_chatAction->setToolTip(QStringLiteral("ИИ-чат (ассистент)"));
    m_chatAction->setObjectName(QStringLiteral("tabSearchChatAction"));

    // 1. Лупа — поиск по проекту (крайняя справа).
    m_searchAction = addAction(makeMagnifierIcon(), QLineEdit::TrailingPosition);
    m_searchAction->setToolTip(QStringLiteral("Поиск по проекту"));
    m_searchAction->setObjectName(QStringLiteral("tabSearchSubmitAction"));

    // Enter и клик по лупе — один и тот же путь.
    connect(m_searchAction, &QAction::triggered,
            this, [this]() { emit submitRequested(query()); });
    connect(this, &QLineEdit::returnPressed,
            this, [this]() { emit submitRequested(query()); });

    connect(m_chatAction, &QAction::triggered,
            this, &TabSearchField::chatRequested);
    connect(m_luckyAction, &QAction::triggered,
            this, [this]() { emit docsRequested(query()); });

    // Оформление под светлую панель меню (#eff0f1). Правило задаём по
    // objectName: topWrapper накатывает общий `QWidget { background:#eff0f1
    // !important; border:none !important; }`, который иначе убил бы и фон,
    // и рамку поля.
    //
    // border-radius = 10px при высоте 20px даёт ровно полукруглые края.
    // padding-left 10px — текст не прилипает к дуге.
    setStyleSheet(QStringLiteral(
        "QLineEdit#tabSearchField {"
        "  background: #ffffff;"
        "  border: 1px solid #cbd5e1;"
        "  border-radius: %1px;"
        "  padding-left: 10px;"
        "  padding-right: 4px;"
        "  color: #232629;"
        "  font-size: 11px;"
        "  selection-background-color: #1a73e8;"
        "  selection-color: #ffffff;"
        "}"
        "QLineEdit#tabSearchField:focus {"
        "  border: 1px solid #1a73e8;"
        "}").arg(kCornerRadius));

    // Размер поля задаётся ПЕРЕОПРЕДЕЛЕНИЕМ sizeHint/minimumSizeHint, а не
    // setFixedSize: topWrapper накатывает на всех потомков глобальный QSS
    // (`QWidget { border:none !important }`), который меняет расчёт высоты
    // QLineEdit, и Qt растягивал поле до 23–32px, ломая строку меню (26px).
    //
    // ОДНАКО: QLineEdit при развёртывании стиля сам вызывает
    // setMinimumHeight() по своим внутренним метрикам (наблюдали
    // minimumSize()=32 при minimumSizeHint()=20), и минимум перебивает
    // максимум. Поэтому жёстко фиксируем и min, и max.
    setMinimumSize(kFieldWidth, kFieldHeight);
    setMaximumSize(kFieldWidth, kFieldHeight);
}

QString TabSearchField::query() const
{
    return text().trimmed();
}

QSize TabSearchField::sizeHint() const
{
    return QSize(kFieldWidth, kFieldHeight);
}

QSize TabSearchField::minimumSizeHint() const
{
    return QSize(kFieldWidth, kFieldHeight);
}

void TabSearchField::showEvent(QShowEvent *event)
{
    QLineEdit::showEvent(event);
    enforceFixedSize();
}

// QLineEdit при развёртывании стиля сам зовёт setMinimumHeight() по метрикам
// шрифта, и минимум (наблюдали 32) перебивает наш максимум (20). Держим
// инвариант на каждом изменении стиля/размера — после базовой обработки.
bool TabSearchField::event(QEvent *e)
{
    const bool result = QLineEdit::event(e);
    switch (e->type()) {
    case QEvent::StyleChange:
    case QEvent::FontChange:
    case QEvent::Polish:
        enforceFixedSize();
        break;
    default:
        break;
    }
    return result;
}

void TabSearchField::enforceFixedSize()
{
    const QSize fixed(kFieldWidth, kFieldHeight);
    if (minimumSize() != fixed)
        setMinimumSize(fixed);
    if (maximumSize() != fixed)
        setMaximumSize(fixed);
    if (size() != fixed)
        resize(fixed);
}
