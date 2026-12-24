#include "Timeline.h"

#include "DateList.h"
#include "Theme.h"

#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

static constexpr int Margin = 24;
static constexpr int AxisY = 34;
static constexpr int MaxTickHeight = 24;

Timeline::Timeline(Session *session, QWidget *parent)
	: QWidget(parent)
	, m_session(session)
{
	setMouseTracking(true);
	setFocusPolicy(Qt::StrongFocus);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	setAccessibleName(tr("Timeline"));
	connect(session, &Session::datesChanged, this, [this] {
		m_hovered = -1;
		updateRange();
		update();
	});
	for (const auto signal : {&Session::currentChanged, &Session::comparedChanged, &Session::checkedChanged})
		connect(session, signal, this, qOverload<>(&QWidget::update));
}

void Timeline::updateRange()
{
	const auto &dates = m_session->dates();
	if (dates.isEmpty())
	{
		m_first = m_last = {};
		return;
	}
	//Whole years
	m_first = QDate(dates.last().date.year(), 1, 1);
	m_last = QDate(dates.first().date.year() + 1, 1, 1);
}

double Timeline::dateToX(QDate date) const
{
	return Margin + double(m_first.daysTo(date)) / m_first.daysTo(m_last) * (width() - 2 * Margin);
}

int Timeline::entryAt(double x) const
{
	const auto &dates = m_session->dates();
	int best = -1;
	double bestDistance = 12;
	for (int i = 0; i < dates.size(); i++)
	{
		const double distance = std::abs(dateToX(dates[i].date) - x);
		if (distance < bestDistance)
		{
			best = i;
			bestDistance = distance;
		}
	}
	return best;
}

void Timeline::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	const Theme::Colors &colors = Theme::colors();
	const auto &dates = m_session->dates();
	painter.fillRect(rect(), palette().color(QPalette::Window));

	if (dates.isEmpty())
	{
		painter.setPen(colors.secondaryText);
		painter.drawText(rect(), Qt::AlignCenter, tr("The timeline shows when imagery of the selected region was captured."));
		return;
	}

	//Year labels
	painter.setPen(QPen(colors.border, 1));
	painter.drawLine(QPointF(Margin, AxisY), QPointF(width() - Margin, AxisY));
	const int firstYear = m_first.year(), lastYear = m_last.year();
	const double yearWidth = (width() - 2.0 * Margin) / (lastYear - firstYear);
	const double labelWidth = fontMetrics().horizontalAdvance(QStringLiteral("0000")) + 14;
	int step = 1;
	for (const int s : {1, 2, 5, 10, 20, 50})
	{
		step = s;
		if (yearWidth * s >= labelWidth)
			break;
	}
	for (int year = firstYear; year <= lastYear; year++)
	{
		const double x = dateToX(QDate(year, 1, 1));
		const bool labeled = year % step == 0 && year < lastYear;
		if (labeled || yearWidth > 5)
		{
			painter.setPen(QPen(colors.border, 1));
			painter.drawLine(QPointF(x, AxisY), QPointF(x, AxisY + (labeled ? 5 : 3)));
		}
		if (labeled)
		{
			painter.setPen(colors.secondaryText);
			painter.drawText(QRectF(x - labelWidth / 2, AxisY + 5, labelWidth, height() - AxisY - 5), Qt::AlignHCenter | Qt::AlignTop, QString::number(year));
		}
	}

	const auto drawTick = [&](int index, const QColor &color, double width) {
		const DateEntry &entry = dates[index];
		const double coverage = m_session->provider() == Provider::Wayback ? 1 : entry.coverage.value_or(1);
		const double x = dateToX(entry.date);
		painter.setPen(QPen(color, width, Qt::SolidLine, Qt::FlatCap));
		painter.drawLine(QPointF(x, AxisY), QPointF(x, AxisY - 6 - (MaxTickHeight - 6) * coverage));
	};
	for (int i = 0; i < dates.size(); i++)
	{
		QColor color = dates[i].checked ? colors.success : colors.secondaryText;
		if (!dates[i].checked && dates[i].coverage.value_or(1) < 1 && m_session->provider() == Provider::TimeMachine)
			color.setAlphaF(0.55f);
		drawTick(i, color, dates[i].checked ? 3 : 2);
	}
	if (m_hovered >= 0 && m_hovered < dates.size())
		drawTick(m_hovered, colors.accent, 3);

	const auto drawMarker = [&](int index, const QColor &color) {
		drawTick(index, color, 3);
		const double x = dateToX(dates[index].date);
		painter.setPen(Qt::NoPen);
		painter.setBrush(color);
		painter.drawEllipse(QPointF(x, AxisY), 5, 5);
	};
	if (m_session->comparedEntry())
		drawMarker(m_session->compared(), colors.warning);
	if (m_session->currentEntry())
		drawMarker(m_session->current(), colors.accent);

	if (hasFocus())
	{
		painter.setPen(QPen(colors.accent, 1, Qt::DotLine));
		painter.setBrush(Qt::NoBrush);
		painter.drawRect(rect().adjusted(2, 2, -3, -3));
	}
}

bool Timeline::event(QEvent *event)
{
	if (event->type() == QEvent::ToolTip)
	{
		const auto *help = static_cast<QHelpEvent *>(event);
		const int index = entryAt(help->pos().x());
		if (index < 0)
			QToolTip::hideText();
		else
			QToolTip::showText(help->globalPos(), formatDate(m_session->dates()[index].date), this);
		return true;
	}
	return QWidget::event(event);
}

void Timeline::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton)
	{
		if (const int index = entryAt(event->position().x()); index >= 0)
			m_session->setCurrent(index);
	}
}

void Timeline::mouseMoveEvent(QMouseEvent *event)
{
	const int hovered = entryAt(event->position().x());
	setCursor(hovered >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
	if (hovered != m_hovered)
	{
		m_hovered = hovered;
		if (hovered >= 0)
			QToolTip::showText(event->globalPosition().toPoint(), formatDate(m_session->dates()[hovered].date), this);
		update();
	}
}

void Timeline::leaveEvent(QEvent *)
{
	m_hovered = -1;
	update();
}

void Timeline::keyPressEvent(QKeyEvent *event)
{
	switch (event->key())
	{
	case Qt::Key_Left:
		m_session->stepCurrent(-1);
		break;
	case Qt::Key_Right:
		m_session->stepCurrent(1);
		break;
	case Qt::Key_Home:
		m_session->setCurrent(int(m_session->dates().size()) - 1);
		break;
	case Qt::Key_End:
		m_session->setCurrent(0);
		break;
	default:
		QWidget::keyPressEvent(event);
	}
}
