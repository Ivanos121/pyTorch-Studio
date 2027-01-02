// tests/neuro_programm_stub_for_highlight_test.cpp
//
// Заглушка главного окна для цели codeeditor-highlight-tests.
//
// Зачем: codeeditor.cpp жёстко связан с Neuro_programm (LSP, интерпретатор,
// кэш ошибок), а тот тянет ВСЁ приложение — WebEngine, libtorch, OpenCV,
// pylsp. Ради одного теста подсветки это не нужно: здесь реализованы ровно
// те методы, которые редактор вызывает во время конструирования и разметки,
// с честными «пустыми» ответами.
//
// ВАЖНО: для приложения файл не участвует в сборке — только в тестовой цели,
// и подменённая реализация НЕ попадает в рабочий бинарник.

#include "neuro_programm.h"

// Статический список ошибок LSP: редактор обращается к нему при отрисовке
// жёлоба. Пустой список — нормальное состояние «диагностик нет».
QList<Neuro_programm::LspErrorData> Neuro_programm::globalLspErrors;

// Указатель на живое главное окно. В тесте его нет: код редактора проверяет
// `if (Neuro_programm::self)` и в этом случае ничего не делает.
Neuro_programm *Neuro_programm::self = nullptr;

// Интерпретатор проекта: пустой путь означает «неизвестен». Запросы к jedi и
// python-скриптам в тесте подсветки не нужны — они и так отсекаются.
QString Neuro_programm::pythonInterpreterPath() const
{
    return QString();
}

// Кэш ошибок по файлу: в тесте диагностик нет.
QList<Neuro_programm::LspErrorData> Neuro_programm::getCachedErrorsForFile(const QString &)
{
    return {};
}

// LSP-запросы в тесте не нужны: без транспортного канала просто молчим.
void Neuro_programm::sendLspRequest(const QString &, const QJsonObject &, int)
{
}
