#pragma once

#include <QButtonGroup>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QWidget>
#include <functional>

class QHBoxLayout;

//Small building blocks which are shared by the panels

/// Sets a property used by the style sheet
template <typename Widget>
Widget *withRole(Widget *widget, const char *role)
{
	widget->setProperty("role", QString::fromLatin1(role));
	return widget;
}

/// Change the role of a widget which is already visible
void setRole(QWidget *widget, const char *role);

QLabel *createLabel(const QString &text, const char *role, QWidget *parent = nullptr);
QToolButton *createToolButton(const QString &icon, const QString &toolTip, QWidget *parent = nullptr);
QPushButton *createLinkButton(const QString &text, QWidget *parent = nullptr);
QFrame *createSeparator(QWidget *parent = nullptr);

QString formatArea(double squareMeters);
QString formatFileSize(double bytes);
QString formatDuration(int seconds);

/// Two or more mutually exclusive options, all of them visible
class SegmentedControl : public QWidget
{
	Q_OBJECT

public:
	explicit SegmentedControl(const QStringList &options, QWidget *parent = nullptr);

	int currentIndex() const { return m_group.checkedId(); }
	void setCurrentIndex(int index);
	QAbstractButton *button(int index) const { return m_group.button(index); }

signals:
	/// Only emitted when changed by the user
	void activated(int index);

private:
	QButtonGroup m_group;
};

/// A header which shows or hides its content
class CollapsibleSection : public QWidget
{
	Q_OBJECT

public:
	CollapsibleSection(const QString &title, QWidget *content, QWidget *parent = nullptr);

	bool isExpanded() const { return m_button->isChecked(); }
	void setExpanded(bool expanded);

signals:
	void toggled(bool expanded);

private:
	QToolButton *m_button;
	QWidget *m_content;
};

/// A message above the map with an optional action
class Banner : public QFrame
{
	Q_OBJECT

public:
	explicit Banner(QWidget *parent = nullptr);

	void showMessage(const QString &message, const QString &action = {}, std::function<void()> callback = {});

private:
	QLabel *m_label;
	QPushButton *m_action;
	std::function<void()> m_callback;
};

/// Text which is shortened to the available width. The full text is shown as tool tip.
class ElidedLabel : public QLabel
{
	Q_OBJECT

public:
	explicit ElidedLabel(Qt::TextElideMode mode, QWidget *parent = nullptr);

	void setFullText(const QString &text);
	QSize minimumSizeHint() const override;

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	void elide();

	Qt::TextElideMode m_mode;
	QString m_text;
};
