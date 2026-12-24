#pragma once

#include "core/ExportRequest.h"
#include "core/Session.h"

#include <QWidget>

class CollapsibleSection;
class ElidedLabel;
class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class SegmentedControl;

/// How and where to export the selected dates
class ExportPanel : public QWidget
{
	Q_OBJECT

public:
	explicit ExportPanel(Session *session, QWidget *parent = nullptr);

	/// One request per output file or folder. Sets the error if some of the options are invalid.
	QVector<ExportRequest> createRequests(QString *error = nullptr) const;
	void saveState() const;
	/// The export button, which should stay visible when the panel is scrolled
	QWidget *footer() const { return m_footer; }

signals:
	void exportRequested();
	void copyCommandRequested();

private:
	void restoreState();
	void updateFormats();
	void updateSpatialReferences();
	void updateState();
	QString extension() const;
	bool mergesDates() const;

	Session *m_session;
	SegmentedControl *m_type;
	QFormLayout *m_form;
	QComboBox *m_format;
	QComboBox *m_dateMatch;
	QComboBox *m_multipleDates;
	QLineEdit *m_folder;
	QLineEdit *m_name;
	ElidedLabel *m_preview;
	CollapsibleSection *m_advanced;
	QFormLayout *m_advancedForm;
	QComboBox *m_spatialReference;
	QLineEdit *m_creationOptions;
	QLineEdit *m_scale;
	QLineEdit *m_offsetX;
	QLineEdit *m_offsetY;
	QCheckBox *m_scaleFirst;
	QWidget *m_transform;
	QLineEdit *m_fileNameFormat;
	QWidget *m_fileNameFormatRow;
	QCheckBox *m_worldFiles;
	QLineEdit *m_database;
	QWidget *m_databaseRow;
	QWidget *m_footer;
	QLabel *m_problem;
	QPushButton *m_export;
	QToolButton *m_copy;
	/// The format to select as soon as the backend has reported which ones it supports
	QString m_preferredFormat;
};
