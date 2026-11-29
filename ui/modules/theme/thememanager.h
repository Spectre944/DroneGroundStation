#ifndef THEMEMANAGER_H
#define THEMEMANAGER_H

/**
    @file  thememanager.h
    @brief Тема программы и размеры текста (как updateAppStyle / applyStyle / processFontSizes в РХБ-2.0).
    @note  Тема — «Налаштування → Інтерфейс → Тема програми» (interface/appTheme):
             0 «Системна»  — :/styles/System.qss, стиль Qt по умолчанию;
             1 «Світла»    — :/styles/WhiteStyle.qss, стиль fusion;
             2 «Windows 11»— :/styles/Win11.qss, стиль Qt по умолчанию.
           Размеры текста — свойство textSize у QLabel (xs / sm / md / lg / xl) в .qss;
           перед применением размеры пересчитываются от настроек:
             md = interface/fontSize (по умолчанию 12), d = interface/fontDelta (по умолчанию 2):
             xs = md − 2d, sm = md − d, md, lg = md + d, xl = md + 2d;
             общий «* { font-size }» и QTableView — md.
           Вспомогательные подписи (пояснения в настройках, «N с тому» в приборах и т. п.) —
           textSize="xs"/"sm" и textRole="secondary" (серый): setRole().
           Применение: apply() — при запуске (MainWindow), requestChange() — после смены темы
           или размера в настройках (с вопросом «зараз / після перезапуску», как в РХБ).
*/

#include <QCoreApplication>
#include <QString>

class QWidget;

class ThemeManager
{
    Q_DECLARE_TR_FUNCTIONS(ThemeManager)
public:
    static void apply(int themeIndex = -1);                 ///< -1 — тема из настроек
    static void requestChange(QWidget *parent, int themeIndex);   ///< -1 — сменился только размер текста
    static QString processFontSizes(const QString &css);

    /// Подпись по ролям стиля: размер (xs / sm / md / lg / xl) и, если задано, роль (secondary)
    static void setRole(QWidget *w, const char *textSize, const char *textRole = nullptr);

    /// Моноширинный шрифт, который не перебивает общее «* { Font-family }» из .qss:
    /// свойство mono="true" (правило *[mono="true"] в каждой теме) + шрифт на случай без темы
    static void setMono(QWidget *w);
};

#endif // THEMEMANAGER_H
