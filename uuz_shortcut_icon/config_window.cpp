#include "config_window.h"


using json = nlohmann::json;

Config_window::Config_window(QWidget* parent) :
	QWidget(parent), filter_path_list(Search_content::get_filter().first),
	filter_suffix_list(Search_content::get_filter().second) {
	ui.setupUi(this);

	main_widget = MainWidget::get_mainWidget();
	if (main_widget == nullptr)
		qFatal("main_widget 为空!!!");

	main_widget->config_window = this;

	// 先卸载钩子，记得关闭该页面的时候重新加上钩子
	WindowsHookKeyEx::getWindowHook()->unInstallHook();
	WindowsHookMouseEx::getWindowHook()->unInstallHook();

	setAttribute(Qt::WA_ShowModal, true); //模态

#ifdef NDEBUG
	//置顶
	this->setWindowFlags(this->windowFlags() | Qt::WindowStaysOnTopHint);
#endif


	init_config();

	init_translate();

	//开机自启配置修改
	connect(ui.checkBox_is_boot_start, &QCheckBox::checkStateChanged, this, &Config_window::slot_checkBoxIsBootStart);
	connect(ui.checkBox_is_glass, &QCheckBox::checkStateChanged, this, &Config_window::slot_checkBoxIsGlass);
	connect(ui.checkBox_is_everything_search, &QCheckBox::toggled, this, [this](bool enabled) {
		main_widget->get_jsonConfig()["is_everything_search"] = enabled;
		emit sig_configUpdate();
	});
	connect(this, &Config_window::sig_configUpdate, main_widget, &MainWidget::slot_modifyConfig);
	connect(ui.btn_apply_grid, &QPushButton::clicked, this, [this]() {
		const int columns = ui.spinBox_grid_columns->value();
		const int rows = ui.spinBox_grid_rows->value();
		auto* grid = main_widget->icons_inner_widget;
		if (!grid->setGridSize(columns, rows)) {
			ui.label_grid_status->setText(tr("现有 %1 个图标，%2 格不足以容纳，请增加行数或列数。")
				.arg(grid->iconCount()).arg(columns * rows));
			return;
		}
		auto& settings = main_widget->get_jsonConfig();
		settings["grid_columns"] = columns;
		settings["grid_rows"] = rows;
		emit sig_configUpdate();
		ui.label_grid_status->setText(tr("已应用：%1 列 × %2 行，共 %3 格。")
			.arg(columns).arg(rows).arg(columns * rows));
	});

	//日志保留天数配置修改
	connect(ui.spinBox_log_day, &QSpinBox::valueChanged, this, &Config_window::slot_spinBoxValueChanged);

	//打开配置文件路径
	connect(ui.btn_openFilePath, &QPushButton::clicked, this, &Config_window::slot_openConfigPath);
	connect(ui.btn_openLogFilePath, &QPushButton::clicked, this, &Config_window::slot_openConfigPath);
	connect(ui.btn_about, &QPushButton::clicked, this, &Config_window::slot_aboutDialog);

	//过滤相关配置修改

	//ctrl和alt和计数器的绑定
	connect(ui.checkBox_Ctrl, &QCheckBox::checkStateChanged, this, &Config_window::slot_checkBoxCtrlChanged);
	connect(ui.checkBox_Alt, &QCheckBox::checkStateChanged, this, &Config_window::slot_checkBoxAltChanged);
	connect(ui.spinBox_Ctrl, QOverload<int>::of(&QSpinBox::valueChanged), this, &Config_window::slot_spinBoxCtrlChanged);
	connect(ui.spinBox_Alt, QOverload<int>::of(&QSpinBox::valueChanged), this, &Config_window::slot_spinBoxAltChanged);



	//快捷键
	ui.lineEdit_shortcut_edit->installEventFilter(this); 

	//清空快捷键输入框按钮
	//2026.04.20 清除快捷键后及时更新配置
	connect(ui.btn_clear, &QPushButton::clicked, this, &Config_window::slot_clearButton_clicked);
	connect(ui.btn_clear, &QPushButton::clicked, main_widget, &MainWidget::slot_modifyConfig);

	//2026.05.01 捕获窗口按钮事件绑定
	connect(ui.toolBtn_windowCapture, &QToolButton::clicked, this, &Config_window::slot_toolBtnWindowCapture);

	refreshWhitelistTable();
}

Config_window::~Config_window() {
	main_widget->config_window = nullptr;
}

void Config_window::closeEvent(QCloseEvent* event) {
	WindowsHookKeyEx::getWindowHook()->installHook();
	WindowsHookMouseEx::getWindowHook()->installHook();
#ifdef _DEBUG
	qDebug() << "钩子挂上成功";
#endif
	QWidget::closeEvent(event);
	this->deleteLater();
}

/**读取配置并赋值*/
void Config_window::init_config() {
	json& json_config = main_widget->get_jsonConfig();
	ui.checkBox_is_everything_search->setChecked(json_config.value("is_everything_search", false));
	ui.spinBox_grid_columns->setRange(IconGrid::MinColumns, IconGrid::MaxColumns);
	ui.spinBox_grid_rows->setRange(IconGrid::MinRows, IconGrid::MaxRows);
	ui.spinBox_grid_columns->setValue(main_widget->icons_inner_widget->gridColumns());
	ui.spinBox_grid_rows->setValue(main_widget->icons_inner_widget->gridRows());
	ui.label_grid_hint->setText(tr("每行 %1–%2 格，每列 %3–%4 格；每格保持 %5 × %5。缩小时自动安置越界图标。")
		.arg(IconGrid::MinColumns).arg(IconGrid::MaxColumns)
		.arg(IconGrid::MinRows).arg(IconGrid::MaxRows).arg(IconGrid::CellSize));

	//开机启动填充
	if (!json_config.contains(is_boot_start)) {
		json_config[is_boot_start] = false;
		emit sig_configUpdate();
	}

	if (json_config.at(is_boot_start).get<bool>()) {
		config_is_boot_start = true;
		ui.checkBox_is_boot_start->setCheckState(Qt::Checked);
	} else {
		config_is_boot_start = false;
		ui.checkBox_is_boot_start->setCheckState(Qt::Unchecked);
	}

	if (!json_config.contains(is_glass)) {
		json_config[is_glass] = false;
		emit sig_configUpdate();
	}
	if (json_config.at(is_glass).get<bool>()) {
		config_is_glass = true;
		ui.checkBox_is_glass->setCheckState(Qt::Checked);
	}

	if (!json_config.contains(whitelist)) {
		json_config[whitelist] = nlohmann::json::array();
		emit sig_configUpdate();
	}

	//todo 设置语言  翻译暂时没做


	//日志保留天数填充
	if (!json_config.contains(log_retain_day)) {
		json_config[log_retain_day] = 7;
		emit sig_configUpdate();
	}
	ui.spinBox_log_day->setValue(json_config[log_retain_day].get<int>());


	//两个文本编辑器内容填充
	QString filter_path = filter_path_list.join("\n");
	QString filter_suffix = filter_suffix_list.join("\n");

	// 检查并设置默认值
	if (!json_config.contains("Ctrl")) json_config["Ctrl"] = true; // 默认 Ctrl 勾选
	if (!json_config.contains("Alt")) json_config["Alt"] = false;
	if (!json_config.contains("CtrlCount")) json_config["CtrlCount"] = 2; // 默认 Ctrl 连按 2 次
	if (!json_config.contains("AltCount")) json_config["AltCount"] = 2;

	ui.textEdit_filterPath->setText(filter_path);
	ui.textEdit_filterSuffix->setText(filter_suffix);

	bool isCtrlChecked = json_config[Ctrl].get<bool>();
	bool isAltChecked = json_config[Alt].get<bool>();
	ui.checkBox_Ctrl->setCheckState(isCtrlChecked ? Qt::Checked : Qt::Unchecked);
	ui.checkBox_Alt->setCheckState(isAltChecked ? Qt::Checked : Qt::Unchecked);
	// 如果 Ctrl 或 Alt 任意一个为 选中，则禁用 lineEdit
	bool enable = !(isCtrlChecked || isAltChecked);
	ui.lineEdit_shortcut_edit->setEnabled(enable);
	if (!enable) ui.lineEdit_shortcut_edit->clear();

	ui.spinBox_Ctrl->setValue(json_config[CtrlCount].get<int>());
	ui.spinBox_Alt->setValue(json_config[AltCount].get<int>());

	const auto& shortcut = json_config[shortcut_key_msg];
	std::vector<std::string> vec_keyName;
	QString keysText;

	if (shortcut.contains("str_key_list")) {
		vec_keyName = shortcut["str_key_list"].get<std::vector<std::string>>();
	}
	for (size_t i = 0; i < vec_keyName.size(); ++i) {
		keysText += QString::fromStdString(vec_keyName[i]);
		if (i != vec_keyName.size() - 1) {
			keysText += "+";
		}
	}

	ui.lineEdit_shortcut_edit->setText(keysText);

}	

/**初始化翻译相关*/
void Config_window::init_translate() {
	ui.checkBox_is_boot_start->setText(tr("开启自启动"));
	ui.label_setLanguage->setText(tr("设置语言"));
	ui.label_log_text->setText(tr("日志保留天数"));
	ui.btn_about->setText(tr("关于"));
	ui.btn_openLogFilePath->setText(tr("打开日志文件"));
	ui.btn_openFilePath->setText(tr("打开配置文件目录"));
	ui.label_filterPath->setText(tr("过滤路径"));
	ui.label_filterSuffix->setText(tr("过滤后缀"));
}

void Config_window::addWhitelist(const QString& name, const QString& exePath, const QString& className, DWORD pid, const QString& title) {
	//避免重复添加，只要 name 一致就认为重复
	json& json_config = main_widget->get_jsonConfig();
	bool exists = false;
	if (json_config.contains("whitelist") && json_config["whitelist"].is_array()) {
		for (auto& item : json_config["whitelist"]) {
			if (item.contains("name") && item["name"] == name.toStdString()) {
				exists = true;
				break;
			}
		}
	}

	//添加到json中，并更新白名单缓存
	if (!exists) {
		json_config["whitelist"].push_back({
			{"name", name.toStdString()},
			{"exePath", exePath.toStdString()},
			{"className", className.toStdString()},
			{"pid", pid},
			{"title", title.toStdString()},
			{"time", QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss").toStdString()}
			});
		emit sig_configUpdate();
	}

	refreshWhitelistTable();
	emit sig_configUpdate();
}

void Config_window::removeWhitelist(int row) {
	auto& json_config = main_widget->get_jsonConfig();
	if (!json_config.contains("whitelist") || !json_config["whitelist"].is_array())
		return;

	auto& arr = json_config["whitelist"];
	if (row < 0 || row >= arr.size())
		return;

	arr.erase(arr.begin() + row);

	refreshWhitelistTable();
	emit sig_configUpdate();
}

void Config_window::refreshWhitelistTable() {
	auto& json_config = main_widget->get_jsonConfig();
	auto* table = ui.tableWidget_whitelist;
	table->setRowCount(0);  // 清空表
	table->setColumnCount(2); //两列

	if (!json_config.contains("whitelist") || !json_config["whitelist"].is_array())
		return;

	QStringList headers;
	headers << "Name" << "移除";
	table->setHorizontalHeaderLabels(headers);
	table->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);	//固定列
	table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	table->setColumnWidth(0, 200);
	table->setColumnWidth(1, 40);

	int row = 0;
	for (auto& item : json_config["whitelist"]) {
		QString name = QString::fromStdString(item.value("name", ""));
		QString exe = QString::fromStdString(item.value("exePath", ""));

		table->insertRow(row);
		//第1列：名称 
		table->setItem(row, 0, new QTableWidgetItem(name));
		//第2列：删除按钮
		QPushButton* btn = new QPushButton(QStringLiteral("×"), table);
		btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
		btn->setStyleSheet(R"(
		 QPushButton {
		 	border: none;
		 	background: transparent;
		 	font-size: 18px;
		 	font-weight: bold;
		 }
		 
		 QPushButton:hover {
		 	background: rgba(255, 0, 0, 40);
		 	color: red;
		 }
		 
		 QPushButton:pressed {
		 	background: rgba(255, 0, 0, 80);
		 }
	   )");

		// 容器（让按钮铺满整个cell）
		QWidget* container = new QWidget(table);
		QHBoxLayout* layout = new QHBoxLayout(container);
		layout->setContentsMargins(0, 0, 0, 0);
		layout->setSpacing(0);
		layout->addWidget(btn);
		container->setLayout(layout);
		table->setCellWidget(row, 1, container);

		// 删除
		connect(btn, &QPushButton::clicked, this, [this, btn]() {
			for (int row = 0; row < ui.tableWidget_whitelist->rowCount(); ++row) {
				QWidget* w = ui.tableWidget_whitelist->cellWidget(row, 1);
				if (!w) 
					continue;
					
				QPushButton* findBtn = w->findChild<QPushButton*>();
				if (findBtn == btn) {
					removeWhitelist(row);
					break;
				}
			}
		});
		row++;
	}
}

//#define USE_AUTOSTART_REGISTRY   // 注册表
//#define USE_AUTOSTART_SHORTCUT   //shell:startup
#define USE_AUTOSTART_TASK         // 任务计划

/** 开机自启设置 */
void Config_window::slot_checkBoxIsBootStart(int state)
{
	json& json_config = main_widget->get_jsonConfig();

	bool enable = (state == 2);

	if (enable == config_is_boot_start)
		return;

	config_is_boot_start = enable;
	json_config["is_boot_start"] = enable;

#ifdef USE_AUTOSTART_REGISTRY
	// ===== 注册表启动 =====
	{
		QString appName = QCoreApplication::applicationName();
		QString appPath = QCoreApplication::applicationFilePath().replace("/", "\\");

		QSettings reg(
			"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",
			QSettings::NativeFormat
		);

		if (enable) {
			reg.setValue(appName, "\"" + appPath + "\"");
			qInfo() << "注册表开机自启设置成功";
		}
		else {
			reg.remove(appName);
			qInfo() << "注册表开机自启取消成功";
		}
	}

#elif defined(USE_AUTOSTART_SHORTCUT)
	// ===== 启动文件夹快捷方式 (程序修改为管理员权限后失效)=====
	{
		QString targetFilePath = QCoreApplication::applicationFilePath();
		QString startupDir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + "/Startup";
		QString shortcutFilePath = startupDir + "/" + QFileInfo(targetFilePath).baseName() + ".lnk";

		if (!enable) {
			QFile shortcutFile(shortcutFilePath);
			if (shortcutFile.exists() && shortcutFile.remove()) {
				qInfo() << "取消开机启动设置成功";
			}
			else {
				qWarning() << "取消开机启动设置失败";
				QMessageBox::warning(this, tr("警告"), tr("取消开机启动设置失败"));
			}
		}
		else {
			QString vbsScript = QDir::temp().absoluteFilePath("createShortcut.vbs");
			QFile file(vbsScript);

			if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
				qWarning() << "Failed to create VBS file.开机启动设置失败";
			}
			else {
				QTextStream out(&file);

				QString targetPath = targetFilePath;
				QString shortcutPath = shortcutFilePath;

				targetPath.replace("/", "\\");
				shortcutPath.replace("/", "\\");

				out << "Set oWS = WScript.CreateObject(\"WScript.Shell\")\n";
				out << "sLinkFile = \"" << shortcutPath << "\"\n";
				out << "Set oLink = oWS.CreateShortcut(sLinkFile)\n";
				out << "oLink.TargetPath = \"" << targetPath << "\"\n";
				out << "oLink.WorkingDirectory = \""
					<< QFileInfo(targetPath).absolutePath().replace("/", "\\") << "\"\n";
				out << "oLink.Save\n";

				file.close();

				QProcess process;
				process.start("wscript", QStringList() << vbsScript);
				process.waitForFinished();

				file.remove();

				qInfo() << "开机启动设置成功";
			}
		}
	}

#elif defined(USE_AUTOSTART_TASK)
	{
		QString appPath = QCoreApplication::applicationFilePath().replace("/", "\\");
		QString workDir = QFileInfo(appPath).absolutePath().replace("/", "\\");
		QString taskName = "uuz_shortcut_icon_AutoStart";

		QProcess process;

		if (enable) {
			// cmd /c "cd /d 工作目录 && 启动程序"
			QString taskCmd = QString("cmd /c start \"\" /D \"%1\" \"%2\"").arg(workDir).arg(appPath);
			process.start("schtasks", { "/create", "/tn", taskName, "/tr", taskCmd, "/sc", "onlogon", "/rl", "highest", "/f" });
			process.waitForFinished();
			if (process.exitCode() == 0) {
				qInfo() << "任务计划开机自启设置成功";
			} else {
				qWarning() << "任务计划设置失败:" << process.readAllStandardError() << process.readAllStandardOutput();
			}
		} else {
			process.start("schtasks", { "/delete", "/tn", taskName, "/f" });
			process.waitForFinished();
			if (process.exitCode() == 0) {
				qInfo() << "任务计划开机自启已取消";
			} else {
				qWarning() << "删除任务失败:" << process.readAllStandardError() << process.readAllStandardOutput();
			}
		}
	}
#endif
	emit sig_configUpdate();
}

//启用毛玻璃效果
void Config_window::slot_checkBoxIsGlass(int state) {
	json& json_config = main_widget->get_jsonConfig();
	if (state == 0) {
		json_config["is_glass"] = false;
	}
	else {
		json_config["is_glass"] = true;
	}
	emit sig_configUpdate();
}

void Config_window::slot_spinBoxValueChanged(int day) {
	json& json_config = main_widget->get_jsonConfig();
	json_config[log_retain_day] = day;
	Logger::getLogger().set_retention_days(7);

	emit sig_configUpdate();
}

void Config_window::slot_openConfigPath() {
	QString filePath_tmp = QCoreApplication::applicationDirPath();

	auto objName = sender()->objectName();
	if (objName == "btn_openLogFilePath") {
		filePath_tmp += "/log";
	}
	else if (objName == "btn_openFilePath") {
		filePath_tmp += "/config";
	}
	QUrl    fileUrl = QUrl::fromLocalFile(filePath_tmp);
	QDesktopServices::openUrl(fileUrl);
	qInfo() << "打开配置文件路径: " << filePath_tmp;
}

void Config_window::slot_aboutDialog() {
	QDialog aboutDialog(this);
	aboutDialog.setWindowTitle(tr("关于"));
	aboutDialog.setMinimumSize(500, 500);

	QVBoxLayout* mainLayout = new QVBoxLayout(&aboutDialog);

	QLabel* linkLabel = new QLabel(&aboutDialog);
	linkLabel->setText("<a href=\"https://github.com/LOVEUUZ/uuz_shortcut_icon\">https://github.com/LOVEUUZ/uuz_shortcut_icon</a>");
	linkLabel->setOpenExternalLinks(true);

	QPushButton* closeButton = new QPushButton(tr("关闭"), &aboutDialog);
	connect(closeButton, &QPushButton::clicked, &aboutDialog, &QDialog::accept);

	mainLayout->addWidget(linkLabel);
	mainLayout->addWidget(closeButton);

	aboutDialog.setLayout(mainLayout);
	aboutDialog.exec();
}



#ifdef _DEBUG
static void printStdVector(const std::vector<uint32_t>& vec) {
	QStringList list;
	for (auto v : vec) {
		list << QString::number(v);
	}
	qDebug() << "按键序列:" << list.join(", ");
}
#endif



static int qtKeyToVk(QKeyEvent* event) {
	int vk = event->nativeVirtualKey();
	int sc = event->nativeScanCode();

	// 根据扫描码区分左右Ctrl和左右Alt（以常见扫描码为例）
	// 左Ctrl扫描码：0x1D
	// 右Ctrl扫描码：0xE01D
	// 左Alt扫描码：0x38
	// 右Alt扫描码：0xE038

	if (vk == VK_CONTROL) {
		if (sc == 0x1D) return VK_LCONTROL;    //左Ctrl 162
		else if (sc == 0xE01D || sc == 0x9D) return VK_RCONTROL; //右Ctrl 163
	}
	else if (vk == VK_MENU) {
		if (sc == 0x38) return VK_LMENU;      //左Alt 164
		else if (sc == 0xE038) return VK_RMENU; //右Alt 165
	}
	return vk;
}

/** 捕获快捷键 */
bool Config_window::eventFilter(QObject* obj, QEvent* event) {
	if (obj == ui.lineEdit_shortcut_edit) {
		// 禁用输入法
		ui.lineEdit_shortcut_edit->setAttribute(Qt::WA_InputMethodEnabled, false);

		if (event->type() == QEvent::KeyPress) {
			QKeyEvent* key_event = static_cast<QKeyEvent*>(event);
			int vk_key = qtKeyToVk(key_event);

			if (vk_key == 0) return true; // 跳过无效键

			if (!recording) {
				recording = true;
				first_key_code = vk_key;
				shortcut_msg = ShortcutKeyMsg(); // 清空旧数据
			}

			if (shortcut_msg.key_value_serial_number.size() >= 3)
				return true;

			if (std::find(shortcut_msg.key_value_serial_number.begin(),
				shortcut_msg.key_value_serial_number.end(),
				vk_key) == shortcut_msg.key_value_serial_number.end()) {

				shortcut_msg.key_value_serial_number.push_back(vk_key);
				shortcut_msg.key_value_total += vk_key;

				QString text = QKeySequence(key_event->key()).toString(QKeySequence::NativeText).toUpper();
				if (text.isEmpty()) {
					switch (vk_key) {
					case Qt::Key_Space: text = "SPACE"; break;
					case Qt::Key_Tab:   text = "TAB"; break;
					default:            text = QString("VK_%1").arg(vk_key); break;
					}
				}

				shortcut_msg.str_key_list.push_back(text.toStdString());

				// 更新 UI 显示
				QStringList key_strings;
				for (const auto& s : shortcut_msg.str_key_list)
					key_strings << QString::fromStdString(s);
				ui.lineEdit_shortcut_edit->setText(key_strings.join('+'));
			}

			return true;
		}

		if (event->type() == QEvent::KeyRelease) {
			QKeyEvent* key_event = static_cast<QKeyEvent*>(event);
			int qt_key = key_event->key();
			int vk_key = qtKeyToVk(key_event);

			if (vk_key == 0) return true;

			if (recording && vk_key == first_key_code) {
				recording = false;
				first_key_code = -1;

#ifdef _DEBUG
				qDebug() << "记录结束，键值总和:" << shortcut_msg.key_value_total;
				printStdVector(shortcut_msg.key_value_serial_number);
#endif
			}

			// 写入配置
			json& json_config = main_widget->get_jsonConfig();
			json_config[shortcut_key_msg] = shortcut_msg;
			emit sig_configUpdate();
			return true;
		}
	}

	return QWidget::eventFilter(obj, event);
}


void Config_window::slot_checkBoxCtrlChanged(int state) {
	json& json_config = main_widget->get_jsonConfig();

	if (state == Qt::Checked) {
		json_config["Ctrl"] = true;
		json_config["Alt"] = false;

		ui.checkBox_Alt->setCheckState(Qt::Unchecked);
		ui.lineEdit_shortcut_edit->setEnabled(false); // 禁用输入框
		ui.lineEdit_shortcut_edit->clear();
	}
	else if (state == Qt::Unchecked) {
		json_config["Ctrl"] = false;

		// 如果 Alt 也未勾选，启用输入框
		if (ui.checkBox_Alt->checkState() == Qt::Unchecked) {
			ui.lineEdit_shortcut_edit->setEnabled(true);
		}
	}
	
	//2026.04.20 Ctrl和Alt任意勾选后清除快捷键输入框的内容
	ui.btn_clear->click();

	emit sig_configUpdate();
}

void Config_window::slot_checkBoxAltChanged(int state) {
	json& json_config = main_widget->get_jsonConfig();

	if (state == Qt::Checked) {
		json_config["Alt"] = true;
		json_config["Ctrl"] = false;

		ui.checkBox_Ctrl->setCheckState(Qt::Unchecked);
		ui.lineEdit_shortcut_edit->setEnabled(false); // 禁用输入框
		ui.lineEdit_shortcut_edit->clear();
	}
	else if (state == Qt::Unchecked) {
		json_config["Alt"] = false;

		// 如果 Ctrl 也未勾选，启用输入框
		if (ui.checkBox_Ctrl->checkState() == Qt::Unchecked) {
			ui.lineEdit_shortcut_edit->setEnabled(true);
		}
	}

	//2026.04.20 Ctrl和Alt任意勾选后清除快捷键输入框的内容
	ui.btn_clear->click();

	emit sig_configUpdate();
}


void Config_window::slot_spinBoxCtrlChanged(int val) {
	json& json_config = main_widget->get_jsonConfig();
	json_config[CtrlCount] = val;
	emit sig_configUpdate();
}

void Config_window::slot_spinBoxAltChanged(int val) {
	json& json_config = main_widget->get_jsonConfig();
	json_config[AltCount] = val;
	emit sig_configUpdate();
}

void Config_window::slot_clearButton_clicked(){
	ui.lineEdit_shortcut_edit->clear();
	shortcut_msg = ShortcutKeyMsg(); // 创建一个新的空数据覆盖旧数据
	recording = false;
	first_key_code = -1;

	json& json_config = main_widget->get_jsonConfig();
	if (json_config.contains(shortcut_key_msg)) {
		json_config.erase(shortcut_key_msg);
	}

	emit sig_configUpdate();
}

//2026.04.20 捕获窗口
void Config_window::slot_toolBtnWindowCapture() {
	auto& overlay = OverlayWidget::ptr_overlayWidget;

	if (!overlay) {
		overlay = new OverlayWidget();
		overlay->setAttribute(Qt::WA_DeleteOnClose);

		connect(overlay, &QObject::destroyed, this, [this]() {
			OverlayWidget::ptr_overlayWidget = nullptr;
		});
	}

	connect(overlay, &OverlayWidget::sigWindowSelected, this, [this](QString name, QString exePath, QString className, DWORD pid, QString title) {
		addWhitelist(name, exePath, className, pid, title);

		main_widget->showNormal();
		main_widget->raise();
		this->showNormal();
		this->raise();
			
		/*
		* 这里曾经在多显示器上出现过很离谱的bug，现象如下：
		* 显示器1中无论是否选取窗口，退出遮罩层后关闭配置窗口，会导致进程崩溃
		*	从日志来看，是鼠标hook的问题。会先卸载，然后重新安装一次
		* 显示器2中就是正常日志，会先安装鼠标hook然后卸载
		* 
		* 完全不清楚原因，重新清理编译也一样，但是开关了下显示器后该bug就不存在了
		*/
		main_widget->showNormal();	
		main_widget->raise(); 
		this->showNormal();
		this->raise();
	});

	connect(overlay, &OverlayWidget::sigCancel,this, [this]() {
		main_widget->showNormal(); 
		main_widget->raise();
		this->showNormal();
		this->raise();
	});

	this->showMinimized();
	main_widget->showMinimized();
	overlay->startSelection();
}
