// Файл: /home/elf/pyTorch-Studio/src/types.h
#pragma once
#include <QString>

// Полное описание одной проблемы, прилетающей от pylsp.
// Используется плашкой диагностики (ErrorOverlayWidget), карточкой проблемы
// (DiagnosticCardWidget) и панелью Problems.
struct DiagnosticIssue {
    int line = 0;          // 0-based строка начала
    int column = 0;        // 0-based колонка начала
    int endLine = 0;       // 0-based строка конца диапазона
    int endColumn = 0;     // 0-based колонка конца диапазона
    QString message;       // Текст сообщения линтера
    QString code;          // Код проблемы: E501, F821, W291 и т.п.
    QString source;        // Источник: pyflakes, flake8, pylsp...
    int severity = 1;      // LSP severity: 1=Error, 2=Warning, 3=Info, 4=Hint
    bool isError = true;   // Производное от severity, оставлено для совместимости

    bool isValid() const { return !message.isEmpty() || line > 0 || column > 0; }
};
