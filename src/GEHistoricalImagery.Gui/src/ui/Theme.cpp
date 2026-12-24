#include "Theme.h"

#include <QApplication>
#include <QFile>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QPixmapCache>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QStyleOption>
#include <QSvgRenderer>

static bool dark = false;
static AppSettings::Theme selectedTheme = AppSettings::Theme::System;

static bool systemIsDark()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
	return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
	static const bool isDark = QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
	return isDark;
#endif
}

const Theme::Colors &Theme::colors()
{
	static const Colors light{
		QColor(0x1D, 0x68, 0xC4), Qt::white, QColor(0xD3, 0xD8, 0xDE), QColor(0x56, 0x61, 0x6C),
		QColor(0x1E, 0x7D, 0x46), QColor(0x95, 0x5A, 0x00), QColor(0xC0, 0x2B, 0x2B), QColor(0xFF, 0xF4, 0xD6)};
	static const Colors darkColors{
		QColor(0x5A, 0xA5, 0xF2), QColor(0x0B, 0x1A, 0x2A), QColor(0x3A, 0x42, 0x4A), QColor(0xA3, 0xAE, 0xB9),
		QColor(0x63, 0xC1, 0x8A), QColor(0xE6, 0xB0, 0x4C), QColor(0xF0, 0x80, 0x80), QColor(0x3D, 0x34, 0x1C)};
	return dark ? darkColors : light;
}

bool Theme::isDark()
{
	return dark;
}

static QPalette createPalette()
{
	const Theme::Colors &colors = Theme::colors();
	const QColor window = dark ? QColor(0x22, 0x27, 0x2C) : QColor(0xF3, 0xF4, 0xF6);
	const QColor base = dark ? QColor(0x1A, 0x1E, 0x22) : QColor(Qt::white);
	const QColor text = dark ? QColor(0xE6, 0xEA, 0xED) : QColor(0x1C, 0x22, 0x28);
	const QColor button = dark ? QColor(0x2E, 0x35, 0x3B) : QColor(0xFC, 0xFC, 0xFD);
	const QColor disabled = dark ? QColor(0x6C, 0x76, 0x80) : QColor(0x9A, 0xA3, 0xAC);

	QPalette palette(button, window);
	palette.setColor(QPalette::Window, window);
	palette.setColor(QPalette::WindowText, text);
	palette.setColor(QPalette::Base, base);
	palette.setColor(QPalette::AlternateBase, window);
	palette.setColor(QPalette::Text, text);
	palette.setColor(QPalette::Button, button);
	palette.setColor(QPalette::ButtonText, text);
	palette.setColor(QPalette::ToolTipBase, dark ? QColor(0x3A, 0x42, 0x4A) : QColor(0x2A, 0x31, 0x38));
	palette.setColor(QPalette::ToolTipText, Qt::white);
	palette.setColor(QPalette::PlaceholderText, colors.secondaryText);
	palette.setColor(QPalette::Highlight, colors.accent);
	palette.setColor(QPalette::HighlightedText, colors.onAccent);
	palette.setColor(QPalette::Link, colors.accent);
	palette.setColor(QPalette::Mid, colors.border);
	for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
		palette.setColor(QPalette::Disabled, role, disabled);
	palette.setColor(QPalette::Disabled, QPalette::Highlight, colors.border);
	palette.setColor(QPalette::Disabled, QPalette::HighlightedText, disabled);
	return palette;
}

static QString createStyleSheet()
{
	const Theme::Colors &colors = Theme::colors();
	QString css = QStringLiteral(R"(
		QToolTip { border: none; padding: 5px 7px; background: %tooltip%; color: white; }
		QToolBar { border: none; border-bottom: 1px solid %border%; padding: 5px 8px; spacing: 3px; }
		QToolBar::separator { background: %border%; width: 1px; margin: 5px 6px; }
		QStatusBar { border-top: 1px solid %border%; }
		QStatusBar::item { border: none; }
		QSplitter::handle { background: %border%; }

		QLabel[role="heading"] { font-weight: 600; }
		QLabel[role="secondary"] { color: %secondary%; }
		QLabel[role="warning"] { color: %warning%; }
		QLabel[role="error"] { color: %error%; }

		QPushButton[role="primary"] {
			background: %accent%; color: %onAccent%; border: 1px solid %accent%; border-radius: 4px; padding: 7px 14px; font-weight: 600;
		}
		QPushButton[role="primary"]:hover { background: %accentHover%; border-color: %accentHover%; }
		QPushButton[role="primary"]:pressed { background: %accentPressed%; border-color: %accentPressed%; }
		QPushButton[role="primary"]:focus { border: 1px solid %text%; }
		QPushButton[role="primary"]:disabled { background: %border%; border-color: %border%; color: %secondary%; }

		QPushButton[role="link"] { border: none; background: transparent; color: %accentText%; padding: 2px 4px; text-align: left; }
		QPushButton[role="link"]:hover, QPushButton[role="link"]:focus { text-decoration: underline; }
		QPushButton[role="link"]:disabled { color: %secondary%; }

		QPushButton[role="segment"] { background: %button%; border: 1px solid %border%; padding: 6px 8px; }
		QPushButton[role="segment"][position="first"] { border-top-left-radius: 4px; border-bottom-left-radius: 4px; }
		QPushButton[role="segment"][position="last"] { border-top-right-radius: 4px; border-bottom-right-radius: 4px; border-left: none; }
		QPushButton[role="segment"]:hover { background: %hover%; }
		QPushButton[role="segment"]:checked { background: %selected%; border-color: %accent%; color: %accentText%; font-weight: 600; }
		QPushButton[role="segment"][position="last"]:checked { border-left: 1px solid %accent%; }
		QPushButton[role="segment"]:focus { text-decoration: underline; }

		QToolButton { border: 1px solid transparent; border-radius: 4px; padding: 5px; }
		QToolButton:hover { background: %hover%; }
		QToolButton:pressed { background: %border%; }
		QToolButton:checked { background: %selected%; border-color: %accent%; }
		QToolButton:focus { border-color: %accent%; }
		QToolButton[popupMode="2"] { padding-right: 14px; }
		QToolButton[role="map"] { background: %window%; border: 1px solid %border%; padding: 6px; }
		QToolButton[role="map"]:hover { background: %hover%; }

		QLineEdit, QPlainTextEdit { background: %base%; border: 1px solid %border%; border-radius: 3px; padding: 3px 4px; }
		QLineEdit:focus, QPlainTextEdit:focus { border-color: %accent%; }
		QLineEdit:disabled { color: %secondary%; background: %window%; }
		QComboBox QLineEdit, QAbstractSpinBox QLineEdit { border: none; padding: 0; background: transparent; }

		QFrame[role="card"] { background: %window%; border: 1px solid %border%; border-radius: 8px; }
		QFrame[role="banner"] { background: %notice%; border: none; border-bottom: 1px solid %border%; }
		QFrame[role="separator"] { background: %border%; max-height: 1px; min-height: 1px; border: none; }
		QFrame[role="verticalSeparator"] { background: %border%; max-width: 1px; min-width: 1px; border: none; }
	)");

	const QColor accentText = dark ? colors.accent : colors.accent.darker(108);
	const auto blend = [](const QColor &a, const QColor &b, double amount) {
		return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * amount), float(a.greenF() + (b.greenF() - a.greenF()) * amount), float(a.blueF() + (b.blueF() - a.blueF()) * amount));
	};
	const QPalette palette = QApplication::palette();
	const QColor button = palette.color(QPalette::Button), text = palette.color(QPalette::WindowText);
	const QPair<QString, QColor> values[] = {
		{QStringLiteral("%tooltip%"), palette.color(QPalette::ToolTipBase)},
		{QStringLiteral("%border%"), colors.border},
		{QStringLiteral("%secondary%"), colors.secondaryText},
		{QStringLiteral("%warning%"), colors.warning},
		{QStringLiteral("%error%"), colors.error},
		{QStringLiteral("%notice%"), colors.notice},
		{QStringLiteral("%accentHover%"), blend(colors.accent, dark ? QColor(Qt::white) : QColor(Qt::black), 0.12)},
		{QStringLiteral("%accentPressed%"), blend(colors.accent, Qt::black, 0.25)},
		{QStringLiteral("%accentText%"), accentText},
		{QStringLiteral("%accent%"), colors.accent},
		{QStringLiteral("%onAccent%"), colors.onAccent},
		{QStringLiteral("%button%"), button},
		{QStringLiteral("%base%"), palette.color(QPalette::Base)},
		{QStringLiteral("%hover%"), blend(button, text, 0.08)},
		{QStringLiteral("%selected%"), blend(button, colors.accent, 0.16)},
		{QStringLiteral("%window%"), palette.color(QPalette::Window)},
		{QStringLiteral("%text%"), text},
	};
	for (const auto &[name, color] : values)
		css.replace(name, color.name());
	return css;
}

namespace
{
/// Fusion's check boxes are almost invisible with a dark palette.
class CheckBoxStyle : public QProxyStyle
{
public:
	using QProxyStyle::QProxyStyle;

	void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
	{
		if (element != PE_IndicatorCheckBox && element != PE_IndicatorItemViewItemCheck)
			return QProxyStyle::drawPrimitive(element, option, painter, widget);

		const Theme::Colors &colors = Theme::colors();
		const bool checked = option->state & State_On, enabled = option->state & State_Enabled;
		const QRectF box = QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5);
		painter->save();
		painter->setRenderHint(QPainter::Antialiasing);
		//Rows with the accent color as background need a border that stands out from it.
		const bool onAccent = element == PE_IndicatorItemViewItemCheck && option->state & State_Selected;
		const bool highlighted = option->state & (State_HasFocus | State_MouseOver) && enabled;
		painter->setPen(!enabled ? colors.border : onAccent ? colors.onAccent : checked || highlighted ? colors.accent : colors.secondaryText);
		painter->setBrush(checked && enabled ? colors.accent : option->palette.color(QPalette::Base));
		painter->drawRoundedRect(box, 3, 3);
		if (checked)
		{
			const auto point = [&box](double x, double y) { return QPointF(box.left() + box.width() * x, box.top() + box.height() * y); };
			painter->setPen(QPen(enabled ? colors.onAccent : colors.secondaryText, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			painter->drawPolyline(QPolygonF{point(0.24, 0.52), point(0.43, 0.71), point(0.77, 0.31)});
		}
		painter->restore();
	}
};
}

static void update()
{
	dark = selectedTheme == AppSettings::Theme::Dark || (selectedTheme == AppSettings::Theme::System && systemIsDark());
	QPixmapCache::clear();
	QApplication::setPalette(createPalette());
	qApp->setStyleSheet(createStyleSheet());
}

void Theme::apply(AppSettings::Theme theme)
{
	//Read the system's palette before it's replaced
	systemIsDark();
	selectedTheme = theme;
	static const bool initialized = [] {
		QApplication::setStyle(new CheckBoxStyle(QStyleFactory::create(QStringLiteral("Fusion"))));
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
		QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, qApp, [] {
			if (selectedTheme == AppSettings::Theme::System)
				update();
		});
#endif
		return true;
	}();
	Q_UNUSED(initialized)
	update();
}

namespace
{
class ThemeIconEngine : public QIconEngine
{
public:
	ThemeIconEngine(const QString &name, bool onAccent)
		: m_name(name)
		, m_onAccent(onAccent)
	{
	}

	void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State) override
	{
		const QPalette palette = QApplication::palette();
		const QColor color = mode == QIcon::Disabled ? palette.color(QPalette::Disabled, QPalette::ButtonText)
			: m_onAccent ? Theme::colors().onAccent
			: palette.color(QPalette::ButtonText);
		QFile file(QStringLiteral(":/icons/%1.svg").arg(m_name));
		if (!file.open(QIODevice::ReadOnly))
			return;
		QSvgRenderer(file.readAll().replace("currentColor", color.name().toLatin1())).render(painter, rect);
	}

	QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
	{
		QPixmap pixmap(size);
		pixmap.fill(Qt::transparent);
		QPainter painter(&pixmap);
		paint(&painter, QRect(QPoint(0, 0), size), mode, state);
		return pixmap;
	}

	QIconEngine *clone() const override { return new ThemeIconEngine(*this); }

private:
	QString m_name;
	bool m_onAccent;
};
}

QIcon Theme::icon(const QString &name)
{
	return QIcon(new ThemeIconEngine(name, false));
}

QIcon Theme::iconOnAccent(const QString &name)
{
	return QIcon(new ThemeIconEngine(name, true));
}
