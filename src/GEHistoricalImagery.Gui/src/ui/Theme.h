#pragma once

#include "core/AppSettings.h"

#include <QColor>
#include <QIcon>

namespace Theme
{
	/// Colors which are not part of QPalette
	struct Colors
	{
		QColor accent;
		QColor onAccent;
		QColor border;
		QColor secondaryText;
		QColor success;
		QColor warning;
		QColor error;
		/// Background of informational banners
		QColor notice;
	};

	const Colors &colors();
	bool isDark();
	/// Also follows the system theme from now on, if that's what was selected
	void apply(AppSettings::Theme theme);

	/// An icon from the resources which always matches the current theme
	QIcon icon(const QString &name);
	/// An icon for buttons with the accent color as background
	QIcon iconOnAccent(const QString &name);
}
