#include "cardheader.h"

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QToolButton>
#include <QVBoxLayout>

#include "backend/utilities/utilities.h"
#include "ui/modules/theme/thememanager.h"

CardHeader::CardHeader(const QString &title, const QString &svgIcon, QWidget *parent)
    : QWidget(parent)
    , m_svg(svgIcon)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(8);

    auto *row = new QHBoxLayout();
    row->setSpacing(8);
    m_icon = new QLabel(this);
    m_icon->setFixedSize(20, 20);
    m_title = new QLabel(title, this);
    QFont f = m_title->font();
    f.setBold(true);
    m_title->setFont(f);
    ThemeManager::setRole(m_title, "md");
    m_state = new QLabel(this);
    m_state->setWordWrap(true);
    ThemeManager::setRole(m_state, "sm", "secondary");

    m_menuButton = new QToolButton(this);
    m_menuButton->setAutoRaise(true);
    m_menuButton->setPopupMode(QToolButton::InstantPopup);
    m_menuButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_menuButton->setIconSize(QSize(18, 18));
    m_menuButton->setToolTip(tr("Налаштування відображення"));
    m_menuButton->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; width: 0; }"));
    m_menuButton->hide();

    // название и состояние делят строку пополам — состояние примерно посередине (как было у спектра)
    row->addWidget(m_icon);
    row->addWidget(m_title, 1);
    row->addSpacing(8);
    row->addWidget(m_state, 1);
    row->addWidget(m_menuButton);
    v->addLayout(row);

    auto *line = new QFrame(this);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Plain);
    line->setStyleSheet(QStringLiteral("color: palette(mid);"));
    v->addWidget(line);

    updateIcons();
}

void CardHeader::setMenu(QMenu *menu)
{
    m_menuButton->setMenu(menu);
    m_menuButton->setVisible(menu != nullptr);
}

void CardHeader::updateIcons()
{
    if (!m_svg.isEmpty())
        m_icon->setPixmap(IconHelper::createThemedIcon(m_svg, QSize(20, 20)).pixmap(20, 20));
    m_menuButton->setIcon(IconHelper::createThemedIcon(QStringLiteral(":/icons/svg/bs5/three-dots-vertical.svg")));
}

void CardHeader::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::PaletteChange)
        updateIcons();
}
