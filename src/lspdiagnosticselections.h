// lspdiagnosticselections.h
#ifndef LSPDIAGNOSTICSELECTIONS_H
#define LSPDIAGNOSTICSELECTIONS_H

// =========================================================================
// Перевод диагностик pylsp в волны подчёркиваний CodeEditor'а.
//
// Почему отдельный файл: NotebookWidget::applyDiagnosticsToCell — чистое
// преобразование «смещение внутри строки → QTextEdit::ExtraSelection» на
// документе. Оно не зависит от NotebookWidget, а его граничные случаи
// (конец документа, пустая диагностика, смещение за пределом строки) —
// самое вероятное место для вылета в QTextCursor::setPosition().
// Поэтому логика вынесена в свободную функцию: её можно прогнать на
// настоящем QTextDocument без GUI и без LSP-сервера.
//
// Уровни LSP (1..4) окрашены ЧЕТЫРЬМЯ разными цветами: раньше всё, что не
// ошибка, рисовалось оранжевым, и информация (3) с подсказкой (4) были
// неотличимы от предупреждения. Палитра одна для редактора, сводки и плашки.
// =========================================================================

#include <QColor>
#include <QList>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QVector>

#include <algorithm>

#include "notebooklspbridge.h"

namespace LspDiagnostics {

// Severity LSP → цвет волны. 1 ошибка, 2 предупреждение, 3 информация,
// 4 подсказка. Неизвестный/нулевой уровень трактуется как ошибка (сервер
// так обычно и поступает: без severity диагностику не присылают).
inline QColor waveColor(int severity)
{
    switch (severity) {
    case 2:  return QColor(235, 145, 15);    // предупреждение — янтарный
    case 3:  return QColor(50, 130, 220);    // информация — синий
    case 4:  return QColor(130, 138, 148);   // подсказка — серый
    case 1:
    default: return QColor(224, 62, 62);    // ошибка — красный
    }
}

// Русское название уровня для плашек и подсказок.
inline QString severityLabel(int severity)
{
    switch (severity) {
    case 2:  return QStringLiteral("Предупреждение");
    case 3:  return QStringLiteral("Информация");
    case 4:  return QStringLiteral("Подсказка");
    case 1:
    default: return QStringLiteral("Ошибка");
    }
}

// =========================================================================
// Что показать в карточке при наведении на подчёркнутый фрагмент.
//
// Раньше CodeEditor брал диагностику из глобального кэша Neuro_programm
// (getCachedErrorsForFile). В блокноте ячейка работает в embedded-режиме и
// этот кэш сознательно не пишется (иначе ячейки затирали бы файл друга), так
// что карточка над волной в ячейке не находила ничего. Здесь — поиск по
// собственным селекциям редактора: он работает одинаково для .py и ячеек.
//
// Возвращает все проблемы, накрывающие позицию (line 0-based, ch — символ
// в строке). Порядок — по важности: ошибка, предупреждение, инфо, подсказка.
// =========================================================================
struct HoverHit {
    int     severity = 1;
    QString code;
    QString message;
    bool    isStyle = false;
    int     line = 0;       // 0-based, строка начала проблемы
};

inline QList<HoverHit>
issuesAtPosition(const QList<QTextEdit::ExtraSelection> &selections,
                 int line, int ch)
{
    QList<HoverHit> hits;
    for (const QTextEdit::ExtraSelection &s : selections) {
        if (s.cursor.isNull() || !s.cursor.hasSelection())
            continue;
        // Подчёркиваем только диагностику: у прочих селекций (поиск,
        // скобки, текущая строка) волны нет, и в карточку они не годятся.
        if (s.format.underlineStyle() != QTextCharFormat::WaveUnderline)
            continue;

        const int start = s.cursor.selectionStart();
        const int end = s.cursor.selectionEnd();
        const QTextBlock block = s.cursor.document()->findBlock(start);
        if (!block.isValid() || block.blockNumber() != line)
            continue;
        const int startCh = start - block.position();
        const int endCh = qMax(startCh + 1, end - block.position());
        if (ch < startCh || ch >= endCh)
            continue;

        HoverHit hit;
        // Уровень восстанавливаем по цвету волны: он единственный источник
        // правды (палитра уровней живёт в waveColor). Серый — подсказка или
        // стиль PEP8 (стиль рисуется серым намеренно, см. forDocument).
        const QColor c = s.format.underlineColor();
        if (c == waveColor(1))
            hit.severity = 1;
        else if (c == waveColor(2))
            hit.severity = 2;
        else if (c == waveColor(3))
            hit.severity = 3;
        else
            hit.severity = 4;

        // Код — первый токен tooltip («E0602 · Ошибка — текст»).
        const QString tip = s.format.toolTip();
        const int sep = tip.indexOf(QStringLiteral(" · "));
        if (sep > 0) {
            hit.code = tip.left(sep);
            const QString rest = tip.mid(sep + 3);
            const int dash = rest.indexOf(QStringLiteral(" — "));
            hit.isStyle = rest.startsWith(QStringLiteral("Стиль PEP8"));
            hit.message = dash >= 0 ? rest.mid(dash + 3) : rest;
        } else {
            hit.message = tip;
        }
        hit.line = line;
        hits.append(hit);
    }

    std::stable_sort(hits.begin(), hits.end(),
                     [](const HoverHit &a, const HoverHit &b) {
                         return a.severity < b.severity;
                     });
    return hits;
}

// Собрать селекции для одного документа.
// Всё, что выходит за пределы документа, пропускается: неверные координаты
// от сервера не должны ронять редактор.
inline QList<QTextEdit::ExtraSelection>
forDocument(QTextDocument *doc,
            const QVector<NotebookLspBridge::CellDiagnostic> &diagnostics)
{
    QList<QTextEdit::ExtraSelection> sel;
    if (!doc)
        return sel;

    const int docLength = doc->characterCount();
    for (const NotebookLspBridge::CellDiagnostic &cd : diagnostics) {
        // Строка вне документа — диагностика устарела после правки.
        const QTextBlock block = doc->findBlockByLineNumber(cd.line);
        if (!block.isValid())
            continue;

        const int blockStart = block.position();
        // characterCount() включает завершающий символ документа, поэтому
        // допустимая позиция курсора — docLength - 1. Именно на границе
        // раньше вызывался setPosition(docLength) и Qt ругался «out of range».
        const int maxPos = qMax(0, docLength - 1);
        const int requestedStart = blockStart + cd.startChar;
        if (requestedStart > maxPos)
            continue;
        const int start = qBound(0, requestedStart, maxPos);

        // Конец минимум на символ дальше начала: волна нулевой длины не видна.
        // qBound(start + 1, end, maxPos) падал бы с ASSERT при start == maxPos
        // (min > max), поэтому верхнюю границу считаем через qMin по порядку.
        const int lastPos = qMax(start + 1, maxPos);
        int end = qMax(start + 1, blockStart + cd.endChar);
        end = qMin(end, lastPos);

        // Стиль PEP8 не конкурирует с логикой: он всегда рисуется волной
        // уровня «подсказка» (серой), даже если pycodestyle присылает
        // severity 2. Иначе E501 выглядел бы как настоящее предупреждение.
        const int severity = cd.isStyle ? 4 : cd.severity;
        QTextEdit::ExtraSelection s;
        s.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        s.format.setUnderlineColor(waveColor(severity));
        // В подсказке видно и уровень, и код: «E0602 · Ошибка — текст».
        const QString label = cd.isStyle ? QStringLiteral("Стиль PEP8")
                                         : severityLabel(severity);
        s.format.setToolTip(cd.code.isEmpty()
                                ? cd.message
                                : QStringLiteral("%1 · %2 — %3")
                                      .arg(cd.code, label, cd.message));
        QTextCursor cur(doc);
        cur.setPosition(start);
        cur.setPosition(end, QTextCursor::KeepAnchor);
        s.cursor = cur;
        sel.append(s);
    }
    return sel;
}

} // namespace LspDiagnostics

#endif // LSPDIAGNOSTICSELECTIONS_H
