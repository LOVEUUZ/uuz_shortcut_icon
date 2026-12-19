#include "icons_inner_widget.h"

#include "mainwidget.h"
#include <algorithm>
#include <QSet>

using json = nlohmann::json;
void installHook();
void unInstallHook();

Icons_inner_widget::Icons_inner_widget(QWidget* parent) :
  QWidget(parent), is_showDashedBorder(false) {
  // ui.setupUi(this);

#ifdef _DEBUG       //接收拖拽，release版本通过右键菜单设置或者关闭
    setAcceptDrops(true);
#endif

  init_coordinateut();

  file_path = QCoreApplication::applicationDirPath() + "/config/config_icon.json";
  init_config();

  auto& settings = MainWidget::get_mainWidget()->get_jsonConfig();
  int columns = IconGrid::readCount(settings, "grid_columns", IconGrid::DefaultColumns,
                                    IconGrid::MinColumns, IconGrid::MaxColumns);
  int rows = IconGrid::readCount(settings, "grid_rows", IconGrid::DefaultRows,
                                 IconGrid::MinRows, IconGrid::MaxRows);
  // 手动缩小配置或旧配置不匹配时，先扩容以容纳已有图标。
  while (columns * rows < iconCount() && rows < IconGrid::MaxRows) ++rows;
  while (columns * rows < iconCount() && columns < IconGrid::MaxColumns) ++columns;
  setGridSize(columns, rows);
  settings["grid_columns"] = columns_;
  settings["grid_rows"] = rows_;

  init_rendering();


  for (auto icon_button : vec_iconButton) {
    init_button_connect(icon_button);
  }
}

Icons_inner_widget::~Icons_inner_widget() {
  file_config->close();
}

/**重绘，主要用于拖动的时候显示和隐藏虚线*/
void Icons_inner_widget::paintEvent(QPaintEvent* event) {
  if (is_showDashedBorder) {
    QPainter painter(this);
    painter.setPen(QPen(Qt::gray, 1, Qt::DashLine)); // 设置为灰色，宽度为1

    for (int column = 0; column <= columns_; ++column) {
      const int x = 12 + column * icon_button_size;
      painter.drawLine(x, 0, x, rows_ * icon_button_size);
    }
    for (int row = 0; row <= rows_; ++row) {
      const int y = row * icon_button_size;
      painter.drawLine(12, y, 12 + columns_ * icon_button_size, y);
    }
  }

  QWidget::paintEvent(event);
}

//右键菜单
bool is_install_hook = true;
#ifdef _DEBUG
bool is_show_move    = true;
#endif
/**右键菜单相关，上面的参数用来控制键盘鼠标hook的挂载卸载*/
void Icons_inner_widget::contextMenuEvent(QContextMenuEvent* event) {
    QMenu contextMenu(this);

    // 设置菜单样式：每一项高度为20px，无图标，边角弧度为15px
    contextMenu.setStyleSheet(
        "QMenu {"
        "  border-radius: 5px;"
        "  background-color: white;"
        "  border: 1px solid #CCCCCC;" // 添加边框以避免阴影与背景混合
        "}"
        "QMenu::item {"
        "  height: 20px;"
        "  padding-left: 10px;"
        "  padding-right: 10px;"
        "  background-color: transparent;"
        "}"
        "QMenu::item:selected {"
        "  background-color: #E0E0E0;"
        "}"
    );

    // 禁用默认阴影
    contextMenu.setWindowFlags(contextMenu.windowFlags() | Qt::NoDropShadowWindowHint);

    // 添加自定义阴影效果
    QGraphicsDropShadowEffect* shadowEffect = new QGraphicsDropShadowEffect(&contextMenu);
    shadowEffect->setBlurRadius(10); // 阴影模糊半径
    shadowEffect->setColor(QColor(0, 0, 0, 60)); // 阴影颜色和透明度
    shadowEffect->setOffset(0, 2); // 阴影偏移量
    contextMenu.setGraphicsEffect(shadowEffect);

    // 添加菜单项
    QAction* action_open_icon_path = contextMenu.addAction(tr("打开路径"));
    QAction* action_add_icon = contextMenu.addAction(tr("新增文件"));
    QAction* action_add_folder = contextMenu.addAction(tr("新增文件夹"));
    QAction* action_change_show_name = contextMenu.addAction(tr("修改名称"));
    QAction* action_delete_icon = contextMenu.addAction(tr("删除"));
    QAction* action_unInstall_hook = contextMenu.addAction(tr("锁定/恢复界面"));
#ifdef _DEBUG
    QAction* action_show_move = contextMenu.addAction(tr("显示区域锁定/可移动"));
#endif
    QAction* action_config = contextMenu.addAction(tr("设置"));

    if (is_install_hook) {
        action_unInstall_hook->setText(tr("锁定界面"));
    }
    else {
        action_unInstall_hook->setText(tr("恢复界面"));
    }

#ifdef _DEBUG
    if (is_show_move) {
        action_show_move->setText("显示可移动");     // 锁定状态显示可移动，这样点击的时候就会变成可移动，下面同理
    }
    else {
        action_show_move->setText("显示锁定");
    }
#endif

    // 用来判断删除是否禁用
    int id = -1;
    {
        action_open_icon_path->setEnabled(false); // 默认禁用
        action_delete_icon->setEnabled(false);
        action_change_show_name->setEnabled(false);
        // 根据鼠标当前相对于该窗口的坐标偏移，可以判断是否在某个格子内，然后判断该格子当前是否有映射
        QPoint localPos = this->mapFromGlobal(QCursor::pos());

#ifdef _DEBUG
        qDebug() << localPos.x() << "," << localPos.y();
#endif

        for (int i = 0; i < vec_config.size(); ++i) {
            QRect coordinateRange(vec_config[i].coordinate.x, vec_config[i].coordinate.y,
                icon_button_size, icon_button_size);
            if (coordinateRange.contains(localPos)) {
                // 包含在内，只要有一个包含在内就能退出循环了
                action_open_icon_path->setEnabled(true);
                action_delete_icon->setEnabled(true);
                action_change_show_name->setEnabled(true); // 默认禁用

                id = vec_config[i].id;

                break;
            }
        }
    }

#ifdef _DEBUG
    qDebug() << "id ==> " << id;
#endif

    // 获取窗口的高度
    int windowHeight = this->height();

    // 获取鼠标相对于窗口的位置
    QPoint localPos = this->mapFromGlobal(event->globalPos());

    // 判断鼠标是否在窗口底部100px内
    bool isNearBottom = (windowHeight - localPos.y()) <= 130;

    // 计算菜单的弹出位置
    QPoint menuPos;
    if (isNearBottom) {
        // 如果靠近底部，菜单向上弹出
        menuPos = this->mapToGlobal(QPoint(localPos.x(), localPos.y() - contextMenu.sizeHint().height()));
    }
    else {
        // 否则正常弹出
        menuPos = event->globalPos();
    }

    // 执行菜单并处理选择
    if (QAction* selectedAction = contextMenu.exec(menuPos)) {
        if (selectedAction == action_open_icon_path) {
            slot_openIconPath(id);
        }
        if (selectedAction == action_add_icon) {
            slot_addIcon();
        }
        else if (selectedAction == action_add_folder) {
            slot_addFolder();
        }
        else if (selectedAction == action_change_show_name) {
            slot_changeShowName(id);
        }
        else if (selectedAction == action_delete_icon) {
            slot_deleteIcon(id);
        }
        else if (selectedAction == action_unInstall_hook) {
            slot_unInstallHook();
        }
        else if (selectedAction == action_config) {
            slot_configWidgetOpen();
        }
#ifdef _DEBUG
        else if (selectedAction == action_show_move) {
            emit sig_action_show_move(is_show_move);
        }
#endif
    }

    QWidget::contextMenuEvent(event);
}

/**处理拖动进入窗口的事件*/
void Icons_inner_widget::dragEnterEvent(QDragEnterEvent* event) {
#ifdef _DEBUG
    qDebug() << "拖入";
#endif
  //当有拖入内容且只有一个内容的时候，接受
  if (acceptDrops() && event->mimeData()->hasUrls()) {
    QList<QUrl> urlList = event->mimeData()->urls();
    if (urlList.size() == 1 && urlList.first().isLocalFile()) {
      event->acceptProposedAction();
      is_showDashedBorder = true;
      update();
      return;
    }
  }
  QWidget::dragEnterEvent(event);
}

/**处理拖动离开窗口的事件*/
void Icons_inner_widget::dragLeaveEvent(QDragLeaveEvent* event) {
#ifdef _DEBUG
    qDebug() << "移出";
#endif
  is_showDashedBorder = false;
  update();

  QWidget::dragLeaveEvent(event);
}


/**处理拖动在窗口内移动的事件*/
void Icons_inner_widget::dragMoveEvent(QDragMoveEvent* event) {
  const auto urls = event->mimeData()->urls();
  is_showDashedBorder = acceptDrops() && urls.size() == 1 && urls.first().isLocalFile()
      && emptyDropIndex(event->position().toPoint()) >= 0;
  if (is_showDashedBorder) event->acceptProposedAction();
  else event->ignore();
  update();
}

/**处理拖动释放的事件*/
void Icons_inner_widget::dropEvent(QDropEvent* event) {
  const auto urls = event->mimeData()->urls();
  if (urls.size() == 1 && urls.first().isLocalFile()
      && addDroppedFile(urls.first().toLocalFile(), event->position().toPoint())) {
    event->acceptProposedAction();
  }
  else {
    event->ignore();
  }
  is_showDashedBorder = false;
  update();
}

int Icons_inner_widget::emptyDropIndex(const QPoint& position) const {
  if (!rect().contains(position)) return -1;
  for (int i = 0; i < vec_coordinate.size(); ++i) {
    const auto & coordinate = vec_coordinate.at(i);
    const QRect cell(coordinate.first, coordinate.second, icon_button_size, icon_button_size);
    if (cell.contains(position)) {
      return map_index_button.contains(i) ? -1 : i;
    }
  }
  return -1;
}

bool Icons_inner_widget::addDroppedFile(const QString& fileName, const QPoint& position) {
  is_showDashedBorder = false;
  update();
  if (!acceptDrops() || !isVisible() || !isEnabled()) {
    qWarning() << "[FileDrop] rejected: grid unavailable; acceptDrops=" << acceptDrops()
               << "visible=" << isVisible() << "enabled=" << isEnabled();
    return false;
  }
  const int index = emptyDropIndex(position);
  if (index < 0) {
    qWarning() << "[FileDrop] rejected: outside a cell or cell occupied; position=" << position
               << "grid rect=" << rect();
    return false;
  }
  const QFileInfo fileInfo(fileName);
  if (fileName.isEmpty() || !fileInfo.isAbsolute()
      || !(fileInfo.isFile() || fileInfo.isDir())) {
    qWarning() << "[FileDrop] rejected: invalid or inaccessible file/folder:" << fileName;
    return false;
  }

  qInfo() << "拖入文件路径: " << fileName;
  handleDroppedItem(fileName, index);
  return true;
}

/**构建Config，修改配置并进行回写*/
void Icons_inner_widget::handleDroppedItem(const QString & fileName, int index) {
  //24-11-20 优化新增icon逻辑, 如果是快捷方式则尝试获取源文件路径
  QString   fileOrigenPath = "";
  QFileInfo fileInfo(fileName);
  if (fileInfo.isSymLink()) {
    fileOrigenPath = fileInfo.symLinkTarget();
  }

  Config  config;
  QString creationTime  = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
  config.id             = index;
  config.fileOrigenPath = fileOrigenPath.toStdString();
  config.fileName       = fileName.toStdString();
  QString name          = QFileInfo(fileName).fileName();
  config.showName       = name.toStdString();
  config.absolutePath   = fileName.toStdString();
  config.creationTime   = creationTime.toStdString();
  config.lastMoveTime   = creationTime.toStdString();
  config.coordinate     = Coordinate(vec_coordinate[index].first, vec_coordinate[index].second);

  auto tmp_qb = new icon_button(this, config);
  init_button_connect(tmp_qb);
  tmp_qb->setGeometry(vec_coordinate[index].first, vec_coordinate[index].second, icon_button_size, icon_button_size);
  connect(tmp_qb, &icon_button::sig_buttonDragged, this, &Icons_inner_widget::slot_showDashedBorder);
  connect(tmp_qb, &icon_button::sig_moveModifyConfig, this, &Icons_inner_widget::slot_moveModifyConfig);
  tmp_qb->show();
  map_index_button[index] = tmp_qb;
  vec_iconButton.push_back(std::move(tmp_qb)); // 将按钮添加到 vec_iconButton
  vec_config.push_back(config);

  //更新配置文件,回写进配置文件
  qDebug() << "新增内容 》》》 " << QString::fromUtf8(config.toJson().dump(4));
  modify_config(ADD, config);
  qInfo() << "新增成功";
}

/**初始化每个icon_button的左上角(x,y)坐标*/
void Icons_inner_widget::init_coordinateut() {
  //1. 以 icons_inner_widget 窗口的坐标为基本计算
  vec_coordinate.clear();
  for (int i = 0; i < rows_; ++i) {
    for (int k = 0; k < columns_; ++k) {
      int             x_tmp = icon_button_size * k + 12; //12是为了坐标计算居中一些
      int             y_tmp = icon_button_size * i;
      QPair<int, int> pair(x_tmp, y_tmp);
      vec_coordinate.append(pair);
    }
  }
}

bool Icons_inner_widget::setGridSize(int columns, int rows) {
  if (columns < IconGrid::MinColumns || columns > IconGrid::MaxColumns
      || rows < IconGrid::MinRows || rows > IconGrid::MaxRows
      || columns * rows < iconCount()) return false;

  QVector<int> positions(vec_config.size(), -1);
  QSet<int> occupied;
  // 保留仍在范围内的行列位置，再按原顺序安置越界图标。
  QVector<int> order;
  for (int i = 0; i < vec_config.size(); ++i) order.append(i);
  std::stable_sort(order.begin(), order.end(), [this](int a, int b) {
    return vec_config[a].id < vec_config[b].id;
  });
  for (int i : order) {
    const auto& position = vec_config[i].coordinate;
    const int column = (position.x - 12) / icon_button_size;
    const int row = position.y / icon_button_size;
    const int index = row * columns + column;
    if (position.x >= 12 && position.y >= 0 && column < columns && row < rows
        && !occupied.contains(index)) {
      positions[i] = index;
      occupied.insert(index);
    }
  }
  int next = 0;
  for (int i : order) {
    if (positions[i] >= 0) continue;
    while (occupied.contains(next)) ++next;
    positions[i] = next;
    occupied.insert(next);
  }

  columns_ = columns;
  rows_ = rows;
  init_coordinateut();
  const auto previousButtons = map_index_button;
  map_index_button.clear();
  bool changed = false;
  for (int i = 0; i < vec_config.size(); ++i) {
    auto& config = vec_config[i];
    auto* button = previousButtons.value(config.id, nullptr);
    const int index = positions[i];
    const auto& cell = vec_coordinate[index];
    changed |= config.id != index || config.coordinate.x != cell.first
                                 || config.coordinate.y != cell.second;
    config.id = index;
    config.coordinate = Coordinate(cell.first, cell.second);
    if (button) {
      button->setGridPosition(index, QPoint(cell.first, cell.second));
      map_index_button[index] = button;
    }
  }
  if (changed) modify_config(MOVE);
  update();
  return true;
}

/**创建并渲染按钮*/
void Icons_inner_widget::init_rendering() {
  for (const auto config : vec_config) {
    auto tmp_qb = new icon_button(this, config);
    tmp_qb->setGeometry(config.coordinate.x, config.coordinate.y, icon_button_size, icon_button_size);
#ifdef _DEBUG
        qDebug() << "Button ID:" << config.id << "Position:" << config.coordinate.x << config.coordinate.y;
#endif
    vec_iconButton.push_back(tmp_qb);     // 将按钮添加到 vec_iconButton
    map_index_button[config.id] = tmp_qb; // 使用一个映射来记录按钮和其索引
  }
}

/**当创建一个新的iconbutton的时候进行信号连接*/
void Icons_inner_widget::init_button_connect(const icon_button* icon_button) {
  connect(icon_button, &icon_button::sig_buttonDragged, this, &Icons_inner_widget::slot_showDashedBorder);
  connect(icon_button, &icon_button::sig_moveModifyConfig, this, &Icons_inner_widget::slot_moveModifyConfig);
  connect(icon_button, &icon_button::sig_modifyConfig, this, &Icons_inner_widget::slot_modifyConfig);
}

/**当没有配置文件的时候创建一个默认的*/
// ReSharper disable once CppMemberFunctionMayBeStatic
QString Icons_inner_widget::first_create_config() {
  // 获取桌面路径和下载文件夹路径
  QString desktopPath   = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
  QString downloadsPath = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);

  // 当前时间 年-月-日 时:分:秒
  QString creationTime = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");

  json jsonArray_ = json::array();

  // 桌面
  Config configDesktop;
  configDesktop.id           = 0;
  configDesktop.fileName     = "Desktop";
  configDesktop.showName     = "Desktop";
  configDesktop.absolutePath = desktopPath.toStdString();
  configDesktop.creationTime = creationTime.toStdString();
  configDesktop.lastMoveTime = creationTime.toStdString();
  configDesktop.coordinate   = Coordinate(vec_coordinate[0].first, vec_coordinate[0].second);
  // configDesktop.count        = 0;
  jsonArray_.push_back(configDesktop.toJson());

  // 下载文件夹
  Config configDownload;
  configDownload.id           = 1;
  configDownload.fileName     = "Download";
  configDownload.showName     = "Download";
  configDownload.absolutePath = downloadsPath.toStdString();
  configDownload.coordinate   = Coordinate(vec_coordinate[1].first, vec_coordinate[1].second);
  // configDownload.count        = 0;
  jsonArray_.push_back(configDownload.toJson());

  return QString::fromStdString(jsonArray_.dump(4));
}

/**初始化读取配置文件内容，如没有内容则写入*/
void Icons_inner_widget::init_config() {
  // 获取目录路径
  QDir dir = QFileInfo(file_path).absoluteDir();
  // 检查目录是否存在，如果不存在则创建它及其父文件夹
  if (!dir.mkpath(".")) {
    qWarning() << "Cannot create directory:" << dir.path();
    return;
  }

  file_config = new QFile(file_path);
  // 可读可写模式打开文件
  if (file_config->open(QIODevice::ReadWrite | QIODevice::Text)) {
    // 如果文件无内容，写入基础内容
    if (file_config->readAll().isEmpty()) {
#ifdef _DEBUG
            qDebug() << "File created:" << file_path;
#endif
      QTextStream out(file_config);
      out << first_create_config(); // 写入
    }
  }

  // 读取文件内容
  file_config->seek(0);
  qstr_config_content   = file_config->readAll();
  str_config_content    = qstr_config_content.toStdString();
  json config_jsonArray = json::parse(str_config_content);
  for (auto & config_json : config_jsonArray) {
    vec_config.push_back(Config::fromJson(config_json));
  }
}

/**增加/移除 配置项目*/
bool Icons_inner_widget::modify_config(Config_operate opt, const Config & config) {
  file_config->seek(0);
  QTextStream out(file_config);
  switch (opt) {
    case ADD: {
      // config_jsonArray.push_back(config.toJson());
      json config_jsonArray;
      for (const auto & config1 : vec_config) {
        config_jsonArray.push_back(config1.toJson());
      }
      file_config->resize(0);
      out << QString::fromUtf8(config_jsonArray.dump(4));
      qInfo() << "写入新配置成功";
      return true;
    }
    case DEL: {
      json config_jsonArray;
      for (const auto & config1 : vec_config) {
        config_jsonArray.push_back(config1.toJson());
      }
      file_config->resize(0);
      out << QString::fromUtf8(config_jsonArray.dump(4));
      return true;
    }
    case MODIFY: //修改和移动同性质
    case MOVE: {
      json config_jsonArray;
      for (const auto & config1 : vec_config) {
        config_jsonArray.push_back(config1.toJson());
      }
      file_config->resize(0);
      out << QString::fromUtf8(config_jsonArray.dump(4));
      return true;
    }
    default: { return false; }
  }
}

bool Icons_inner_widget::modify_config(Config_operate opt) {
  Config occupy;
  return modify_config(opt, occupy);
}


/**槽，控制拖动的时候虚线是否显示，主动调用update()*/
void Icons_inner_widget::slot_showDashedBorder(bool is_moving) {
  if (is_moving) {
    is_showDashedBorder = true; // 显示虚线
    update();
  }
  else {
    is_showDashedBorder = false; // 隐藏虚线
    update();
  }
}

/**槽，拖动之后修改配置*/
void Icons_inner_widget::slot_moveModifyConfig(int new_index, int old_index) {
  if (new_index < 0 || new_index >= vec_coordinate.size()) return;
  //先从保存区获取该按钮对象指针
  auto it = map_index_button.find(old_index);
  if (it == map_index_button.end()) {
    qWarning() << "未找到对应索引, 移动失败";
    return;
  }

  if (old_index != it.key()) {
    qWarning() << "移动的时候未找到对应索引 ==>  old_index = " << old_index << "  it.key = " << it.key();
    return;
  }

  if (map_index_button.contains(new_index)) {
    qWarning() << "新索引已存在，无法移动";
    return;
  }

  icon_button* move_button = it.value();
  map_index_button.remove(it.key());
  map_index_button[new_index] = move_button;


  for (auto & config : vec_config) {
    if (config.id == old_index) {
      config.id            = new_index;
      QString creationTime = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
      config.lastMoveTime  = creationTime.toStdString();
      //在移动完成后再发的信号，所以直接获取坐标偏移
      config.coordinate.x = move_button->pos().x();
      config.coordinate.y = move_button->pos().y();
      break;
    }
  }
  modify_config(MOVE);
}

/**槽，将修改的配置回写进文件*/
void Icons_inner_widget::slot_modifyConfig(const Config & config_) {
  qInfo() << "修改配置文件";

  //先从保存区获取该按钮对象指针
  auto it = map_index_button.find(config_.id);
  if (it == map_index_button.end()) {
    qWarning() << "未找到对应索引, 修改失败";
    return;
  }

  icon_button* move_button = it.value();
  for (auto & config : vec_config) {
    if (config.id == config_.id) {
      QString creationTime = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
      config.lastMoveTime  = creationTime.toStdString();
      //在移动完成后再发的信号，所以直接获取坐标偏移
      config.coordinate.x = move_button->pos().x();
      config.coordinate.y = move_button->pos().y();

      //修改显示名称
      config.showName = config_.showName;

      break;
    }
  }
  modify_config(MODIFY);
}

/**槽，点击按钮的时候打开对应文件夹*/
void Icons_inner_widget::slot_openIconPath(int id) {
  auto ptr_icon_button = map_index_button.find(id);
  if (ptr_icon_button != map_index_button.end()) {
    auto btn = ptr_icon_button.value();

    QFileInfo fileInfo(btn->getFilePath());
    if (fileInfo.exists()) {
      // 调用Windows资源管理器打开文件夹
      QStringList args;
      args << "/select," << QDir::toNativeSeparators(btn->getFilePath());
      QProcess::startDetached("explorer", args);
    }
    else {
      qWarning() << "路径不存在";
    }
  }
}

/**槽，寻找存放icon按钮的位置*/
int Icons_inner_widget::findEmptyPosition() {
  for (int index = 0; index < vec_coordinate.size(); ++index) {
    if (auto it = map_index_button.find(index); it != map_index_button.end()) {
      //查到了,说明该位置有按钮了，跳过继续下一个
      continue;
    }
    return index;
  }
  qWarning() << "无可用位置，当前网格容量为" << vec_coordinate.size();
  return -1;
}

/**槽，右键增加icon按钮*/
void Icons_inner_widget::slot_addIcon() {
  //记得打开这些新窗口前卸载掉鼠标键盘钩子并在最后加回来
  unInstallHook();

  QString fileName = QFileDialog::getOpenFileName(this, tr("选择文件"), "", tr("所有文件 (*)"));
  if (fileName.isEmpty()) {
      installHook();
      return;
  }
  //从索引1开始遍历，直到找到空位索引在进行添加
  int index = findEmptyPosition();
  if (index == -1) {
    qWarning() << "新增失败";
    installHook();
    return;
  }

  //找到空位了，放在该位置后手动显示
  Config  config;
  QString creationTime = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
  config.id            = index;
  config.fileName      = fileName.toStdString();
  QString fileName_    = QFileInfo(fileName).fileName();
  config.showName      = fileName_.toStdString();
  config.absolutePath  = fileName.toStdString();
  config.creationTime  = creationTime.toStdString();
  config.lastMoveTime  = creationTime.toStdString();
  config.coordinate    = Coordinate(vec_coordinate[index].first, vec_coordinate[index].second);
  // config.count         = 0;

  auto tmp_qb = new icon_button(this, config);
  init_button_connect(tmp_qb);

  tmp_qb->setGeometry(vec_coordinate[index].first, vec_coordinate[index].second, icon_button_size, icon_button_size);
  connect(tmp_qb, &icon_button::sig_buttonDragged, this, &Icons_inner_widget::slot_showDashedBorder);
  connect(tmp_qb, &icon_button::sig_moveModifyConfig, this, &Icons_inner_widget::slot_moveModifyConfig);
  tmp_qb->show();
  map_index_button[index] = tmp_qb;
  vec_iconButton.push_back(std::move(tmp_qb)); // 将按钮添加到 vec_iconButton
  vec_config.push_back(config);

  //更新配置文件,回写进配置文件
  modify_config(ADD, config);
  qInfo() << "新增成功";

  installHook();
}

/**槽，右键新增文件夹*/
void Icons_inner_widget::slot_addFolder() {
  //记得打开这些新窗口前卸载掉鼠标键盘钩子并在最后加回
  unInstallHook();

  QString fileName = QFileDialog::getExistingDirectory(this, tr("选择文件夹"),
                                                       QString(QStandardPaths::writableLocation(
                                                         QStandardPaths::HomeLocation)), //初始路径文档？好像是这个
                                                       QFileDialog::ShowDirsOnly);
  if (fileName.isEmpty()) {
      installHook();
      return;
  }
  //从索引1开始遍历，直到找到空位索引在进行添加
  int index = findEmptyPosition();
  if (index == -1) {
    qWarning() << "新增失败";
    installHook();
    return;
  }

  //处理新增
  handleDroppedItem(fileName, index);

  installHook();
}

/**槽，修改icon按钮的显示名称*/
void Icons_inner_widget::slot_changeShowName(int id) {
  auto ptr_icon_button = map_index_button.find(id);
  if (ptr_icon_button != map_index_button.end()) {
    icon_button* button = ptr_icon_button.value();
    emit button->sig_changeShowName(); //进行修改
  }
}

/**槽，右键删除icon*/
void Icons_inner_widget::slot_deleteIcon(int id) {
  auto ptr_icon_button = map_index_button.find(id);
  if (ptr_icon_button != map_index_button.end()) {
    // 移除 QMap 中的元素
    icon_button* buttonToRemove = ptr_icon_button.value();
    map_index_button.remove(id);

    // 遍历 QVector，找到并移除对应的按钮
    for (int i = 0; i < vec_iconButton.size(); ++i) {
      if (vec_iconButton[i] == buttonToRemove) {
        vec_iconButton.removeAt(i);
        break;
      }
    }
    buttonToRemove->deleteLater(); //移除该按钮
    vec_config.removeIf([id](const Config & config) {
      return config.id == id;
    });

    modify_config(DEL);
  }
}

/**槽，右键的锁定界面，卸载或者安装hook*/
void Icons_inner_widget::slot_unInstallHook() {
  //锁定，卸载钩子
  if (is_install_hook) {
    WindowsHookMouseEx::getWindowHook()->unInstallHook();
    WindowsHookKeyEx::getWindowHook()->unInstallHook();
    is_install_hook = false;
    setAcceptDrops(true);
  }
  else {
    //注册钩子
    WindowsHookMouseEx::getWindowHook()->installHook();
    WindowsHookKeyEx::getWindowHook()->installHook();
    is_install_hook = true;
    setAcceptDrops(false);
  }
  is_showDashedBorder = false;
  update();
  emit fileDropAcceptanceChanged();
}


/**槽，右键菜单 打开设置界面*/
void Icons_inner_widget::slot_configWidgetOpen() {
  auto config_window = new Config_window(); //传的是 Mainwidget
  config_window->show();
}

void Icons_inner_widget::hideEvent(QHideEvent* event) {
  // is_install_hook = false;
  // slot_unInstallHook();

  QWidget::hideEvent(event);
}


void static installHook(){
    WindowsHookMouseEx::getWindowHook()->installHook();
    WindowsHookKeyEx::getWindowHook()->installHook();
}
void static unInstallHook(){
    WindowsHookMouseEx::getWindowHook()->unInstallHook();
    WindowsHookKeyEx::getWindowHook()->unInstallHook();
}
