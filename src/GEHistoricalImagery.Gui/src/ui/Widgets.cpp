#include "Widgets.h"

#include "Theme.h"

#include <QBoxLayout>
#include <QLocale>
#include <QResizeEvent>
#include <QStyle>

void setRole(QWidget *widget, const char *role)
{
	const QString value = QString::fromLatin1(role);
	if (widget->property("role").toString() == value)
		return;
	widget->setProperty("role", value);
	widget->style()->unpolish(widget);
	widget->style()->polish(widget);
}

QLabel *createLabel(const QString &text, const char *role, QWidget *parent)
{
	auto *label = withRole(new QLabel(text, parent), role);
	label->setWordWrap(true);
	return label;
}

QToolButton *createToolButton(const QString &icon, const QString &toolTip, QWidget *parent)
{
	auto *button = new QToolButton(parent);
	button->setIcon(Theme::icon(icon));
	button->setIconSize({18, 18});
	button->setToolTip(toolTip);
	button->setAccessibleName(toolTip);
	button->setAutoRaise(true);
	return button;
}

QPushButton *createLinkButton(const QString &text, QWidget *parent)
{
	auto *button = withRole(new QPushButton(text, parent), "link");
	button->setCursor(Qt::PointingHandCursor);
	return button;
}

QFrame *createSeparator(QWidget *parent)
{
	return withRole(new QFrame(parent), "separator");
}

QString formatArea(double squareMeters)
{
	const QLocale locale;
	if (squareMeters < 1e5)
		return QObject::tr("%1 m²").arg(locale.toString(squareMeters, 'f', 0));
	const double km = squareMeters / 1e6;
	return QObject::tr("%1 km²").arg(locale.toString(km, 'f', km < 100 ? 2 : 0));
}

QString formatFileSize(double bytes)
{
	return QLocale().formattedDataSize(qint64(bytes), bytes < 10 * 1024 * 1024 ? 1 : 0, QLocale::DataSizeTraditionalFormat);
}

QString formatDuration(int seconds)
{
	if (seconds < 60)
		return QObject::tr("%1 s").arg(seconds);
	if (seconds < 3600)
		return QObject::tr("%1 min %2 s").arg(seconds / 60).arg(seconds % 60);
	return QObject::tr("%1 h %2 min").arg(seconds / 3600).arg(seconds % 3600 / 60);
}

SegmentedControl::SegmentedControl(const QStringList &options, QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	for (int i = 0; i < options.size(); i++)
	{
		auto *button = withRole(new QPushButton(options[i], this), "segment");
		button->setProperty("position", i == 0 ? QStringLiteral("first") : i == options.size() - 1 ? QStringLiteral("last") : QStringLiteral("middle"));
		button->setCheckable(true);
		//Only show the focus when the keyboard is used
		button->setFocusPolicy(Qt::TabFocus);
		m_group.addButton(button, i);
		layout->addWidget(button, 1);
	}
	m_group.button(0)->setChecked(true);
	connect(&m_group, &QButtonGroup::idClicked, this, &SegmentedControl::activated);
}

void SegmentedControl::setCurrentIndex(int index)
{
	m_group.button(index)->setChecked(true);
}

CollapsibleSection::CollapsibleSection(const QString &title, QWidget *content, QWidget *parent)
	: QWidget(parent)
	, m_button(createToolButton(QStringLiteral("chevron-right"), {}, this))
	, m_content(content)
{
	m_button->setText(title);
	m_button->setAccessibleName(title);
	m_button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_button->setCheckable(true);
	//The arrow already shows the state.
	m_button->setStyleSheet(QStringLiteral("QToolButton:checked { background: transparent; border-color: transparent; } QToolButton { padding-left: 0; }"));

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(4);
	layout->addWidget(m_button, 0, Qt::AlignLeft);
	layout->addWidget(content);
	content->hide();

	connect(m_button, &QToolButton::toggled, this, [this](bool expanded) {
		m_button->setIcon(Theme::icon(expanded ? QStringLiteral("chevron-down") : QStringLiteral("chevron-right")));
		m_content->setVisible(expanded);
		emit toggled(expanded);
	});
}

void CollapsibleSection::setExpanded(bool expanded)
{
	m_button->setChecked(expanded);
}

Banner::Banner(QWidget *parent)
	: QFrame(parent)
	, m_label(new QLabel(this))
	, m_action(createLinkButton({}, this))
{
	withRole(this, "banner");
	m_label->setWordWrap(true);
	m_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
	auto *icon = new QLabel(this);
	icon->setPixmap(Theme::icon(QStringLiteral("warning")).pixmap(18, 18));
	auto *close = createToolButton(QStringLiteral("close"), tr("Dismiss"), this);

	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(12, 6, 6, 6);
	layout->addWidget(icon);
	layout->addWidget(m_label, 1);
	layout->addWidget(m_action);
	layout->addWidget(close);
	hide();

	connect(close, &QToolButton::clicked, this, &QWidget::hide);
	connect(m_action, &QPushButton::clicked, this, [this] {
		hide();
		if (m_callback)
			m_callback();
	});
}

void Banner::showMessage(const QString &message, const QString &action, std::function<void()> callback)
{
	m_label->setText(message);
	m_action->setText(action);
	m_action->setVisible(!action.isEmpty());
	m_callback = std::move(callback);
	show();
}

ElidedLabel::ElidedLabel(Qt::TextElideMode mode, QWidget *parent)
	: QLabel(parent)
	, m_mode(mode)
{
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
}

void ElidedLabel::setFullText(const QString &text)
{
	m_text = text;
	elide();
}

QSize ElidedLabel::minimumSizeHint() const
{
	return {40, QLabel::minimumSizeHint().height()};
}

void ElidedLabel::resizeEvent(QResizeEvent *event)
{
	QLabel::resizeEvent(event);
	elide();
}

void ElidedLabel::elide()
{
	const QString elided = fontMetrics().elidedText(m_text, m_mode, width());
	setText(elided);
	setToolTip(elided == m_text ? QString() : m_text);
}
