#include "thememanager.h"

#include <QApplication>
#include <QFile>
#include <QMap>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QStyle>
#include <QStyleFactory>

#include "backend/settings/settings.h"

namespace {

const char *KEY_THEME = "interface/appTheme";
const char *KEY_SIZE  = "interface/fontSize";
const char *KEY_DELTA = "interface/fontDelta";

/// Стиль Qt, с которым запустилась программа (для «Системна» и «Windows 11»)
QString defaultStyle()
{
    static const QString name = qApp->style() ? qApp->style()->name() : QString();
    return name;
}

} // namespace

/**
    @brief Пересчитать размеры текста в .qss от настроек (как processFontSizes в РХБ).
*/
QString ThemeManager::processFontSizes(const QString &css)
{
    Settings &settings = Settings::instance();
    bool ok = false;
    int md = settings.getValue(KEY_SIZE).toString().toInt(&ok);
    if (!ok || md <= 0)
        md = 12;
    int delta = settings.getValue(KEY_DELTA).toString().toInt(&ok);
    if (!ok || delta < 0)
        delta = 2;                      // пусто в настройках — обычная разница размеров

    const QMap<QString, int> sizeMap = {
        {QStringLiteral("xs"), qMax(6, md - 2 * delta)},
        {QStringLiteral("sm"), qMax(6, md - delta)},
        {QStringLiteral("md"), md},
        {QStringLiteral("lg"), md + delta},
        {QStringLiteral("xl"), md + 2 * delta},
    };

    QString result = css;
    // 1. QLabel[textSize="xx"] { font-size: NNpt; }
    for (auto it = sizeMap.cbegin(); it != sizeMap.cend(); ++it) {
        const QRegularExpression re(QStringLiteral(R"((\[textSize="%1"\]\s*\{[^}]*?)font-size:\s*\d+pt)").arg(it.key()),
                                    QRegularExpression::CaseInsensitiveOption);
        result.replace(re, QStringLiteral(R"(\1font-size: %1pt)").arg(it.value()));
    }
    // 2. общий * { font-size: NNpt; } и 3. QTableView { font-size: NNpt; } — md
    for (const char *sel : {R"((\*\s*\{[^}]*?)font-size:\s*\d+pt)", R"((QTableView\s*\{[^}]*?)font-size:\s*\d+pt)"}) {
        const QRegularExpression re(QString::fromLatin1(sel), QRegularExpression::CaseInsensitiveOption);
        result.replace(re, QStringLiteral(R"(\1font-size: %1pt)").arg(md));
    }
    return result;
}

void ThemeManager::apply(int themeIndex)
{
    defaultStyle();                     // запомнить исходный стиль до первой смены
    if (themeIndex < 0)
        themeIndex = Settings::instance().getValue(KEY_THEME).toInt();

    QString fileName;
    QString styleName = defaultStyle();
    switch (themeIndex) {
    case 1:  fileName = QStringLiteral(":/styles/WhiteStyle.qss"); styleName = QStringLiteral("fusion"); break;
    case 2:  fileName = QStringLiteral(":/styles/Win11.qss"); break;
    default: fileName = QStringLiteral(":/styles/System.qss"); break;
    }

    if (!styleName.isEmpty() && qApp->style()->name().compare(styleName, Qt::CaseInsensitive) != 0) {
        if (QStyle *style = QStyleFactory::create(styleName))
            QApplication::setStyle(style);
    }

    QString css;
    QFile file(fileName);
    if (file.open(QFile::ReadOnly))
        css = QString::fromUtf8(file.readAll());
    qApp->setStyleSheet(css.isEmpty() ? css : processFontSizes(css));
}

/**
    @brief Тема или размер текста изменены в настройках: применить сейчас или после перезапуска.
    @note  Применение таблицы стилей ко всем окнам может занять несколько секунд — спрашиваем,
           как в РХБ. Значение уже сохранено в настройках.
*/
void ThemeManager::requestChange(QWidget *parent, int themeIndex)
{
    QMessageBox box(parent);
    box.setWindowTitle(tr("Оновлення стилю"));
    box.setIcon(QMessageBox::Question);
    box.setText(tr("Застосування нового стилю може на кілька секунд пригальмувати програму."));
    box.setInformativeText(tr("Що зробити?"));
    QPushButton *now = box.addButton(tr("Застосувати зараз"), QMessageBox::AcceptRole);
    box.addButton(tr("Після перезапуску"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() == now)
        apply(themeIndex);
}

void ThemeManager::setMono(QWidget *w)
{
    if (!w)
        return;
    QFont f = w->font();
    f.setFamily(QStringLiteral("Consolas"));
    f.setStyleHint(QFont::Monospace);
    w->setFont(f);
    w->setProperty("mono", true);
    w->style()->unpolish(w);
    w->style()->polish(w);
}

void ThemeManager::setRole(QWidget *w, const char *textSize, const char *textRole)
{
    if (!w)
        return;
    if (textSize)
        w->setProperty("textSize", QString::fromLatin1(textSize));
    if (textRole)
        w->setProperty("textRole", QString::fromLatin1(textRole));
    // если виджет уже оформлен — переприменить стиль по новым свойствам
    w->style()->unpolish(w);
    w->style()->polish(w);
}
