// Файл: /home/elf/pyTorch-Studio/src/types.h
#pragma once
#include <QString>

struct DiagnosticIssue {
    int line = 0;
    int column = 0;
    QString message;
    bool isError = true;
};
