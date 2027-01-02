// docslookup.h
#ifndef DOCSLOOKUP_H
#define DOCSLOOKUP_H

// =========================================================================
// DocsLookup — «Мне повезёт»: куда отправить пользователя за документацией.
//
// Кнопка 🎲 в строке меню не спрашивает «какой сайт открыть»: она определяет
// символ под курсором и ведёт на ЕГО страницу.
//
// Определение идёт по убыванию точности:
//
//   1. Паспорт символа от jedi (scripts/fetch_docs.py): qualname вида
//      «os.path.join», «torch.nn.Linear», «numpy.zeros». Это единственный
//      способ различить одноимённые символы из разных модулей (torch.zeros
//      и numpy.zeros — разные страницы).
//   2. Эвристика по слову и тексту файла: маркеры библиотек (torch, np.,
//      pd., cv2. …), имена модулей стандартной библиотеки (os, json, re …),
//      встроенные функции (print, len …), расширение файла (.ipynb → Jupyter).
//   3. Fallback — честное «не удалось определить» (ok == false). Раньше в
//      этом случае молча открывалась главная docs.python.org, и было
//      непонятно, почему «os» ведёт на общую страницу Python.
//
// Логика намеренно вынесена в чистый модуль (как projectsearch.h): никакого
// Qt GUI, только QString — её можно покрыть тестами без окон.
//
// ВАЖНО про якоря. Страницы поиска (?q=...) у Sphinx-документации открываются
// во встроенном браузере плохо: у OpenCV их отбивает Cloudflare (403), у
// PyTorch адрес переехал на docs.pytorch.org. Поэтому для известных семейств
// строим ПРЯМЫЕ адреса страниц (generated/…, library/…, reference/api/…),
// а поиск оставляем только как последний рубеж.
// =========================================================================

#include <QString>
#include <QStringList>

namespace DocsLookup {

// Результат определения.
struct Target {
    QString url;     // готовый адрес (прямая страница или, в крайнем случае, поиск)
    QString source;  // «PyTorch», «Python: os», «STM32» — для подписи в доке
    QString note;    // пояснение, если определить точно не удалось
    bool ok = false; // удалось ли осмысленно определить символ
};

// Главная точка входа.
//   word      — токен под курсором (может включать точку: «np.zeros»)
//   qualname  — полное имя от jedi («numpy.zeros»); пустое, если jedi не помог
//   hintUrl   — url из паспорта символа (источник: docs/stdlib/site-packages)
//   filePath  — путь активного файла (.py / .ipynb / .c / .h)
//   fileText  — текст файла (нужен для разбора «import numpy as np»);
//               в тестах можно не передавать
Target resolve(const QString &word,
               const QString &qualname,
               const QString &hintUrl,
               const QString &filePath,
               const QString &fileText = QString());

// Упрощённая форма (совместимость и тесты): только контекст и файл.
Target resolve(const QString &context, const QString &filePath);

// Разрешён ли домен для ВСТРОЕННОГО браузера.
//
// Это не косметика: в main.cpp у WebEngine отключён sandbox и стоят флаги
// --disable-web-security, поэтому пускать его на произвольные сайты нельзя.
// Всё, что не в списке, уходит в системный браузер.
bool isAllowedUrl(const QString &url);

// Список доменов, которым разрешён встроенный показ. Экспортируется
// для тестов и для подписи в панели.
QStringList allowedHosts();

} // namespace DocsLookup

#endif // DOCSLOOKUP_H
