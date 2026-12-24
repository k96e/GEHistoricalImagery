#include "DateList.h"

#include "Theme.h"

#include <QApplication>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>

QString formatDate(QDate date)
{
	//Unambiguous in all languages, and the same as in file names
	return isoDate(date);
}

static QString describeCaptures(const DateEntry &entry)
{
	if (entry.captures.isEmpty())
		return {};
	QStringList dates;
	for (const Capture &capture : entry.captures)
	{
		QString text = formatDate(capture.date);
		if (entry.captures.size() > 1 && capture.coverage)
			text += QStringLiteral(" (%1)").arg(QLocale().toString(*capture.coverage * 100, 'f', 0) + QLatin1Char('%'));
		dates += text;
	}
	return DateListModel::tr("Captured %1").arg(dates.join(QStringLiteral(", ")));
}

DateListModel::DateListModel(Session *session, QObject *parent)
	: QAbstractListModel(parent)
	, m_session(session)
{
	connect(session, &Session::datesChanged, this, [this] {
		beginResetModel();
		m_rows = int(m_session->dates().size());
		endResetModel();
	});
	connect(session, &Session::checkedChanged, this, [this] { notify({Qt::CheckStateRole}); });
	connect(session, &Session::comparedChanged, this, [this] { notify({ComparedRole}); });
}

void DateListModel::notify(const QVector<int> &roles)
{
	if (m_rows > 0)
		emit dataChanged(index(0), index(m_rows - 1), roles);
}

int DateListModel::rowCount(const QModelIndex &parent) const
{
	return parent.isValid() ? 0 : m_rows;
}

QVariant DateListModel::data(const QModelIndex &index, int role) const
{
	if (!index.isValid() || index.row() >= m_session->dates().size())
		return {};
	const DateEntry &entry = m_session->dates()[index.row()];
	switch (role)
	{
	case Qt::DisplayRole:
		return formatDate(entry.date);
	case Qt::ToolTipRole:
	{
		QStringList lines;
		if (entry.captures.isEmpty() && entry.coverage)
			lines += tr("%1% of the region is covered").arg(QLocale().toString(*entry.coverage * 100, 'f', 1));
		if (const QString captures = describeCaptures(entry); !captures.isEmpty())
			lines += captures;
		return lines.join(QLatin1Char('\n'));
	}
	case Qt::AccessibleDescriptionRole:
		return data(index, Qt::ToolTipRole);
	case Qt::CheckStateRole:
		return entry.checked ? Qt::Checked : Qt::Unchecked;
	case CoverageRole:
		return entry.captures.isEmpty() && entry.coverage ? QVariant(*entry.coverage) : QVariant();
	case CapturesRole:
		return describeCaptures(entry);
	case ComparedRole:
		return m_session->compared() == index.row();
	case YearRole:
		return entry.date.year();
	}
	return {};
}

bool DateListModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
	if (role != Qt::CheckStateRole)
		return false;
	m_session->setChecked(index.row(), value.toInt() == Qt::Checked);
	return true;
}

Qt::ItemFlags DateListModel::flags(const QModelIndex &) const
{
	return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable | Qt::ItemNeverHasChildren;
}

void DateFilterModel::setCompleteOnly(bool completeOnly)
{
	m_completeOnly = completeOnly;
	invalidateFilter();
}

void DateFilterModel::setYear(int year)
{
	m_year = year;
	invalidateFilter();
}

bool DateFilterModel::filterAcceptsRow(int row, const QModelIndex &parent) const
{
	const QModelIndex index = sourceModel()->index(row, 0, parent);
	if (m_year != 0 && index.data(DateListModel::YearRole).toInt() != m_year)
		return false;
	const QVariant coverage = index.data(DateListModel::CoverageRole);
	return !m_completeOnly || !coverage.isValid() || coverage.toDouble() >= 1;
}

static constexpr int Margin = 8;
static constexpr int BarWidth = 44;

QRect DateDelegate::checkBoxRect(const QStyleOptionViewItem &option) const
{
	const QStyle *style = option.widget ? option.widget->style() : QApplication::style();
	const int size = style->pixelMetric(QStyle::PM_IndicatorWidth, &option, option.widget);
	return {option.rect.left() + Margin, option.rect.center().y() - size / 2, size, size};
}

QSize DateDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
	const bool twoLines = !index.data(DateListModel::CapturesRole).toString().isEmpty();
	return {200, option.fontMetrics.height() * (twoLines ? 2 : 1) + 12};
}

void DateDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
	QStyleOptionViewItem item(option);
	initStyleOption(&item, index);
	const QStyle *style = item.widget ? item.widget->style() : QApplication::style();
	style->drawPrimitive(QStyle::PE_PanelItemViewItem, &item, painter, item.widget);

	const bool selected = item.state & QStyle::State_Selected;
	const Theme::Colors &colors = Theme::colors();
	const QColor text = item.palette.color(selected ? QPalette::HighlightedText : QPalette::Text);
	const QColor secondary = selected ? text : colors.secondaryText;

	QStyleOptionViewItem checkBox(item);
	checkBox.rect = checkBoxRect(item);
	checkBox.state &= ~(QStyle::State_HasFocus | QStyle::State_On | QStyle::State_Off);
	checkBox.state |= index.data(Qt::CheckStateRole).toInt() == Qt::Checked ? QStyle::State_On : QStyle::State_Off;
	style->drawPrimitive(QStyle::PE_IndicatorItemViewItemCheck, &checkBox, painter, item.widget);

	painter->save();
	QRect content = item.rect.adjusted(checkBox.rect.width() + 2 * Margin, 6, -Margin, -6);
	const QString captures = index.data(DateListModel::CapturesRole).toString();
	QRect firstLine = content;
	if (!captures.isEmpty())
		firstLine.setHeight(content.height() / 2);

	painter->setPen(text);
	painter->drawText(firstLine, Qt::AlignVCenter | Qt::AlignLeft, index.data(Qt::DisplayRole).toString());

	if (index.data(DateListModel::ComparedRole).toBool())
	{
		const QString label = tr("Compared");
		const int x = firstLine.left() + item.fontMetrics.horizontalAdvance(index.data(Qt::DisplayRole).toString()) + 10;
		painter->setPen(secondary);
		painter->drawText(firstLine.adjusted(x - firstLine.left(), 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, label);
	}

	if (!captures.isEmpty())
	{
		const QRect secondLine = content.adjusted(0, content.height() / 2, 0, 0);
		painter->setPen(secondary);
		painter->drawText(secondLine, Qt::AlignVCenter | Qt::AlignLeft, item.fontMetrics.elidedText(captures, Qt::ElideRight, secondLine.width()));
	}
	else if (const QVariant coverage = index.data(DateListModel::CoverageRole); coverage.isValid())
	{
		const double value = coverage.toDouble();
		//Don't round up to 100% if something is missing
		const int percent = value >= 1 ? 100 : std::min(99, qRound(value * 100));
		const int percentWidth = item.fontMetrics.horizontalAdvance(QStringLiteral("100%"));
		painter->setPen(secondary);
		painter->drawText(firstLine, Qt::AlignVCenter | Qt::AlignRight, QString::number(percent) + QLatin1Char('%'));

		const QRectF bar(firstLine.right() - percentWidth - 8 - BarWidth, firstLine.center().y() - 1, BarWidth, 4);
		painter->setRenderHint(QPainter::Antialiasing);
		painter->setPen(Qt::NoPen);
		QColor background = selected ? text : colors.border;
		if (selected)
			background.setAlphaF(0.35f);
		painter->setBrush(background);
		painter->drawRoundedRect(bar, 2, 2);
		painter->setBrush(selected ? text : value >= 1 ? colors.success : colors.warning);
		painter->drawRoundedRect(QRectF(bar.topLeft(), QSizeF(bar.width() * value, bar.height())), 2, 2);
	}
	painter->restore();
}

bool DateDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index)
{
	const auto toggle = [&] {
		const bool checked = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
		return model->setData(index, checked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
	};
	if (event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick)
	{
		const auto *mouse = static_cast<QMouseEvent *>(event);
		//Everything left of the date, because the box itself is hard to hit
		if (mouse->button() != Qt::LeftButton || mouse->position().x() > checkBoxRect(option).right() + Margin / 2)
			return false;
		return event->type() == QEvent::MouseButtonRelease ? toggle() : true;
	}
	if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Space)
		return toggle();
	return false;
}
