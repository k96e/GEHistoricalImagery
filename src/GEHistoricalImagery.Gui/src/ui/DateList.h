#pragma once

#include "core/Session.h"

#include <QAbstractListModel>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>

/// The available dates, newest first
class DateListModel : public QAbstractListModel
{
	Q_OBJECT

public:
	enum Role
	{
		CoverageRole = Qt::UserRole,
		CapturesRole,
		ComparedRole,
		YearRole
	};

	explicit DateListModel(Session *session, QObject *parent = nullptr);

	int rowCount(const QModelIndex &parent = {}) const override;
	QVariant data(const QModelIndex &index, int role) const override;
	bool setData(const QModelIndex &index, const QVariant &value, int role) override;
	Qt::ItemFlags flags(const QModelIndex &index) const override;

private:
	void notify(const QVector<int> &roles);

	Session *m_session;
	int m_rows = 0;
};

class DateFilterModel : public QSortFilterProxyModel
{
	Q_OBJECT

public:
	using QSortFilterProxyModel::QSortFilterProxyModel;

	void setCompleteOnly(bool completeOnly);
	/// 0 = all
	void setYear(int year);

protected:
	bool filterAcceptsRow(int row, const QModelIndex &parent) const override;

private:
	bool m_completeOnly = false;
	int m_year = 0;
};

/// Check box, date, and how much of the region is covered
class DateDelegate : public QStyledItemDelegate
{
	Q_OBJECT

public:
	using QStyledItemDelegate::QStyledItemDelegate;

	void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
	bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index) override;

private:
	QRect checkBoxRect(const QStyleOptionViewItem &option) const;
};

QString formatDate(QDate date);
