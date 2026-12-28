#include "vp_cad_main_window.h"

#include "vp_cad_document.h"
#include "vp_cad_viewport.h"
#include "vp_cad_workspace_widget.h"
#include "vp_command_line_widget.h"
#include "vp_dialog_service.h"
#include "vp_document_recovery_manager.h"
#include "vp_icon_provider.h"
#include "vp_shortcut_manager.h"
#include "vp_theme_manager.h"
#include "vp_toolpath_simulation_controller.h"

#include <QAction>
#include <QCloseEvent>
#include <QKeySequence>
#include <QMenu>
#include <QToolButton>
#include <SARibbonApplicationButton.h>
#include <SARibbonBar.h>
#include <SARibbonCategory.h>
#include <SARibbonPanel.h>
#include <SARibbonQuickAccessBar.h>
#include <SARibbonTabBar.h>

namespace Vp
{
VpCadMainWindow::VpCadMainWindow(VpThemeManager& theme_manager, QWidget* parent)
    : SARibbonMainWindow(parent, SARibbonMainWindowStyleFlag::UseRibbonMenuBar |
                                     SARibbonMainWindowStyleFlag::UseNativeFrame),
      m_theme_manager(theme_manager), m_shortcut_manager(std::make_unique<VpShortcutManager>()),
      m_document(std::make_unique<VpCadDocument>())
{
    setObjectName(QStringLiteral("smartCadMainWindow"));
    setMinimumSize(1120, 720);
    resize(1440, 900);
    createActions();
    createRibbon();
    createDockingWorkspace();
    m_simulation_controller = std::make_unique<VpToolpathSimulationController>(
        m_document.get(), m_workspace->viewport(), this);
    createStatusBarWidgets();
    connectDocument();
    m_recovery_manager = std::make_unique<VpDocumentRecoveryManager>(m_document.get(), this);
    connect(m_recovery_manager.get(), &VpDocumentRecoveryManager::recoveryFailed, this,
            [this](const QString& error_message)
            {
                m_command_line->appendMessage(tr("自动保存失败：%1").arg(error_message));
            });
    m_recovery_manager->start();
    connect(&m_theme_manager, &VpThemeManager::themeChanged, this,
            [this](VpThemeMode)
            {
                refreshIcons();
            });
    connect(&m_theme_manager, &VpThemeManager::uiScaleChanged, this,
            &VpCadMainWindow::applyUiScale);
    restoreWorkspace();
    applyUiScale(m_theme_manager.uiScalePercent());
    refreshIcons();
    updateWindowTitle();
}

VpCadMainWindow::~VpCadMainWindow()
{
    if (m_workspace && m_workspace->viewport())
    {
        QObject::disconnect(m_workspace->viewport(), &VpCadViewport::toolModeChanged, this,
                            &VpCadMainWindow::updateToolButtonHighlight);
    }
    m_tool_actions.clear();
    m_icon_actions.clear();
}

void VpCadMainWindow::closeEvent(QCloseEvent* event)
{
    if (!maybeSave())
    {
        event->ignore();
        return;
    }
    saveWorkspace();
    event->accept();
}

void VpCadMainWindow::createRibbon()
{
    SARibbonBar* ribbon = ribbonBar();
    ribbon->setContentsMargins(3, 0, 3, 0);
    ribbon->setRibbonStyle(SARibbonBar::RibbonStyleCompactThreeRow);
    ribbon->setTitleBarHeight(34);
    ribbon->setTabBarHeight(28);
    ribbon->setCategoryHeight(128);
    ribbon->setPanelTitleHeight(1);
    ribbon->quickAccessBar()->setIconSize(QSize(24, 24));
    ribbon->quickAccessBar()->hide();
    ribbon->setMinimumMode(false);
    ribbon->setTabDoubleClickToMinimumMode(false);

    m_application_button = ribbon->applicationButton();
    m_application_button->hide();

    auto* file_menu = new QMenu(this);
    file_menu->addAction(m_new_action);
    file_menu->addAction(m_open_action);
    file_menu->addAction(m_import_svg_action);
    file_menu->addAction(m_import_bitmap_action);
    file_menu->addAction(m_svg_fill_action);
    file_menu->addAction(m_svg_deduplicate_action);
    file_menu->addSeparator();
    file_menu->addAction(m_save_action);
    file_menu->addAction(m_save_as_action);
    file_menu->addAction(m_export_dxf_action);
    file_menu->addAction(m_export_dwg_action);

    SARibbonCategory* file_category = ribbon->addCategoryPage(tr("文件"));
    file_category->setObjectName(QStringLiteral("smartFileCategory"));
    file_category->addPanel(tr(""))->setVisible(false);
    SARibbonCategory* draw_category = ribbon->addCategoryPage(tr("绘图"));
    SARibbonCategory* modify_category = ribbon->addCategoryPage(tr("修改"));
    SARibbonCategory* annotate_category = ribbon->addCategoryPage(tr("注释"));
    SARibbonCategory* simulation_category = ribbon->addCategoryPage(tr("模拟"));
    SARibbonCategory* view_category = ribbon->addCategoryPage(tr("视图"));
    SARibbonCategory* help_category = ribbon->addCategoryPage(tr("帮助"));
    draw_category->setObjectName(QStringLiteral("smartDrawCategory"));
    modify_category->setObjectName(QStringLiteral("smartModifyCategory"));
    annotate_category->setObjectName(QStringLiteral("smartAnnotationCategory"));
    simulation_category->setObjectName(QStringLiteral("smartSimulationCategory"));
    view_category->setObjectName(QStringLiteral("smartViewCategory"));
    help_category->setObjectName(QStringLiteral("smartHelpCategory"));

    connect(ribbon, &SARibbonBar::currentRibbonTabChanged, this,
            [this, ribbon, file_menu](int index)
            {
                if (index == 0)
                {
                    QPoint popup_pos = ribbon->ribbonTabBar()->tabRect(0).bottomLeft();
                    popup_pos = ribbon->ribbonTabBar()->mapToGlobal(popup_pos);
                    file_menu->popup(popup_pos);
                    ribbon->setCurrentIndex(m_previous_tab_index);
                }
                else
                {
                    m_previous_tab_index = index;
                }
            });

    SARibbonPanel* draw_panel = draw_category->addPanel(tr("基础绘图"));
    draw_panel->addLargeAction(m_line_action);
    draw_panel->addLargeAction(m_circle_action, QToolButton::MenuButtonPopup);
    draw_panel->addLargeAction(m_ellipse_action);
    draw_panel->addLargeAction(m_spline_action);
    SARibbonPanel* svg_panel = draw_category->addPanel(tr("SVG"));
    svg_panel->addLargeAction(m_import_svg_action);
    svg_panel->addLargeAction(m_svg_fill_action);
    svg_panel->addLargeAction(m_svg_deduplicate_action, QToolButton::MenuButtonPopup);
    QAction* polyline_action = createToolAction(tr("多段线"), VpIconType::DrawPolyline,
                                                VpToolMode::Polyline, "draw.polyline");
    QAction* rectangle_action = createToolAction(tr("矩形"), VpIconType::DrawRectangle,
                                                 VpToolMode::Rectangle, "draw.rectangle");
    draw_panel->addLargeAction(polyline_action);
    draw_panel->addLargeAction(m_arc_action, QToolButton::MenuButtonPopup);
    draw_panel->addLargeAction(rectangle_action);
    const struct VpShapeActionSpec
    {
        const char* text;
        VpIconType icon_type;
        VpStandardShapeType shape_type;
        const char* command_id;
    } shape_specs[]{
        {"五角星", VpIconType::ShapeStar, VpStandardShapeType::FivePointStar, "draw.star"},
        {"三角形", VpIconType::ShapeTriangle, VpStandardShapeType::Triangle, "draw.triangle"},
        {"五边形", VpIconType::ShapePentagon, VpStandardShapeType::Pentagon, "draw.pentagon"},
        {"六边形", VpIconType::ShapeHexagon, VpStandardShapeType::Hexagon, "draw.hexagon"},
        {"八边形", VpIconType::ShapeOctagon, VpStandardShapeType::Octagon, "draw.octagon"},
        {"菱形", VpIconType::ShapeDiamond, VpStandardShapeType::Diamond, "draw.diamond"},
    };
    for (const VpShapeActionSpec& shape_spec : shape_specs)
    {
        QAction* shape_action = createAction(tr(shape_spec.text), shape_spec.icon_type);
        registerShortcutAction(shape_action, QString::fromLatin1(shape_spec.command_id));
        registerToolAction(shape_action, VpToolMode::StandardShape);
        connect(shape_action, &QAction::triggered, this,
                [this, shape_type = shape_spec.shape_type]()
                {
                    m_workspace->viewport()->setStandardShapeType(shape_type);
                });
        draw_panel->addLargeAction(shape_action);
    }

    SARibbonPanel* modify_panel = modify_category->addPanel(tr("全部修改"));
    modify_panel->addLargeAction(
        createToolAction(tr("移动"), VpIconType::Move, VpToolMode::Move, "modify.move"));
    modify_panel->addLargeAction(
        createToolAction(tr("复制"), VpIconType::Copy, VpToolMode::Copy, "modify.copy"));
    modify_panel->addLargeAction(
        createToolAction(tr("旋转"), VpIconType::Rotate, VpToolMode::Rotate, "modify.rotate"));
    modify_panel->addLargeAction(
        createToolAction(tr("缩放"), VpIconType::Scale, VpToolMode::Scale, "modify.scale"));
    modify_panel->addLargeAction(
        createToolAction(tr("镜像"), VpIconType::Mirror, VpToolMode::Mirror, "modify.mirror"));
    modify_panel->addLargeAction(
        createToolAction(tr("修剪"), VpIconType::Trim, VpToolMode::Trim, "modify.trim"));
    modify_panel->addLargeAction(
        createToolAction(tr("延伸"), VpIconType::Extend, VpToolMode::Extend, "modify.extend"));
    modify_panel->addLargeAction(
        createToolAction(tr("打断"), VpIconType::Break, VpToolMode::Break, "modify.break"));
    modify_panel->addLargeAction(
        createToolAction(tr("合并"), VpIconType::Join, VpToolMode::Join, "modify.join"));
    modify_panel->addLargeAction(
        createToolAction(tr("分解"), VpIconType::Explode, VpToolMode::Explode, "modify.explode"));
    modify_panel->addLargeAction(
        createToolAction(tr("拉伸"), VpIconType::Stretch, VpToolMode::Stretch, "modify.stretch"));
    modify_panel->addLargeAction(createToolAction(tr("拉长"), VpIconType::Lengthen,
                                                  VpToolMode::Lengthen, "modify.lengthen"));
    modify_panel->addLargeAction(createToolAction(tr("编辑多段线"), VpIconType::PolylineEdit,
                                                  VpToolMode::PolylineEdit,
                                                  "modify.polyline_edit"));
    modify_panel->addLargeAction(createToolAction(tr("编辑样条"), VpIconType::SplineEdit,
                                                  VpToolMode::SplineEdit, "modify.spline_edit"));
    QAction* grip_action = createAction(tr("夹点编辑"), VpIconType::Grip);
    grip_action->setObjectName(QStringLiteral("smartGripAction"));
    registerShortcutAction(grip_action, QStringLiteral("modify.grip"));
    configureGripAction(grip_action);
    modify_panel->addLargeAction(grip_action, QToolButton::MenuButtonPopup);
    modify_panel->addLargeAction(
        createToolAction(tr("圆角"), VpIconType::Fillet, VpToolMode::Fillet, "modify.fillet"));
    modify_panel->addLargeAction(
        createToolAction(tr("倒角"), VpIconType::Chamfer, VpToolMode::Chamfer, "modify.chamfer"));
    modify_panel->addLargeAction(
        createToolAction(tr("混接曲线"), VpIconType::Blend, VpToolMode::Blend, "modify.blend"));
    modify_panel->addLargeAction(
        createToolAction(tr("对齐"), VpIconType::Align, VpToolMode::Align, "modify.align"));
    modify_panel->addLargeAction(createToolAction(tr("矩形阵列"), VpIconType::ArrayRect,
                                                  VpToolMode::ArrayRect, "modify.array_rect"));
    modify_panel->addLargeAction(createToolAction(tr("环形阵列"), VpIconType::ArrayPolar,
                                                  VpToolMode::ArrayPolar, "modify.array_polar"));
    modify_panel->addLargeAction(createToolAction(tr("路径阵列"), VpIconType::ArrayPath,
                                                  VpToolMode::ArrayPath, "modify.array_path"));
    modify_panel->addLargeAction(createToolAction(tr("编辑阵列"), VpIconType::ArrayEdit,
                                                  VpToolMode::ArrayEdit, "modify.array_edit"));
    modify_panel->addLargeAction(
        createToolAction(tr("偏移"), VpIconType::Offset, VpToolMode::Offset, "modify.offset"));

    configureBooleanPanel(modify_category);
    configureQuickOperationPanel(modify_category);

    configureViewOptions(view_category);

    SARibbonPanel* annotation_panel = annotate_category->addPanel(tr("标注"));
    QAction* dimension_action =
        createToolAction(tr("线性标注"), VpIconType::Dimension, VpToolMode::LinearDimension,
                         "annotation.dimension_linear");
    QAction* text_action =
        createToolAction(tr("文字"), VpIconType::Text, VpToolMode::Text, "annotation.text");
    QAction* hatch_action =
        createToolAction(tr("填充"), VpIconType::Hatch, VpToolMode::Hatch, "annotation.hatch");
    annotation_panel->addLargeAction(dimension_action);
    configureDimensionPanel(annotation_panel);
    annotation_panel->addLargeAction(text_action);
    annotation_panel->addLargeAction(hatch_action);
    configureHatchPanel(annotation_panel);
    configureAnnotationPanel(annotation_panel);

    configureSimulationPanel(simulation_category);

    SARibbonPanel* theme_panel = help_category->addPanel(tr("主题"));
    theme_panel->addLargeAction(m_theme_action, QToolButton::InstantPopup);

    SARibbonPanel* recovery_panel = help_category->addPanel(tr("图形维护"));
    QAction* recovery_action = createAction(tr("图形恢复"), VpIconType::Recovery);
    QAction* recovery_copy_action = createAction(tr("立即自动保存"), VpIconType::Save);
    QAction* audit_action = createAction(tr("审计并修复"), VpIconType::Audit);
    registerShortcutAction(recovery_action, QStringLiteral("file.recovery"));
    registerShortcutAction(recovery_copy_action, QStringLiteral("file.autosave"));
    registerShortcutAction(audit_action, QStringLiteral("file.audit"));
    connect(recovery_action, &QAction::triggered, this, &VpCadMainWindow::showRecoveryManager);
    connect(recovery_copy_action, &QAction::triggered, this, &VpCadMainWindow::createRecoveryCopy);
    connect(audit_action, &QAction::triggered, this,
            [this]()
            {
                runDocumentAudit(true);
            });
    recovery_panel->addLargeAction(recovery_action);
    recovery_panel->addLargeAction(recovery_copy_action);
    recovery_panel->addLargeAction(audit_action);

    SARibbonPanel* extension_panel = help_category->addPanel(tr("扩展"));
    QAction* settings_action = createAction(tr("界面比例"), VpIconType::UiScale);
    QAction* shortcut_action = createAction(tr("修改快捷键"), VpIconType::Settings);
    shortcut_action->setObjectName(QStringLiteral("smartModifyShortcutsAction"));
    connect(settings_action, &QAction::triggered, this, &VpCadMainWindow::showInterfaceSettings);
    registerShortcutAction(shortcut_action, QStringLiteral("ui.shortcuts"));
    connect(shortcut_action, &QAction::triggered, this, &VpCadMainWindow::showShortcutSettings);
    extension_panel->addLargeAction(settings_action);
    extension_panel->addLargeAction(shortcut_action);

    SARibbonPanel* help_panel = help_category->addPanel(tr("帮助"));
    QAction* help_action =
        createAction(tr("使用帮助"), VpIconType::Help, QKeySequence::HelpContents);
    registerShortcutAction(help_action, QStringLiteral("help.contents"),
                           QKeySequence::HelpContents);
    connect(
        help_action, &QAction::triggered, this,
        [this]()
        {
            VpDialogService::information(
                this, tr("vectorPath 使用帮助"),
                tr("绘图：LINE/L、CIRCLE/C、ELLIPSE/EL、SPLINE/SPL、PLINE/PL、ARC/A、RECTANG/REC\n"
                   "标准图形：STAR、TRIANGLE、PENTAGON、HEXAGON、OCTAGON、DIAMOND\n"
                   "修改：MOVE/M、COPY/CO、ROTATE/RO、SCALE/SC、MIRROR/MI、"
                   "TRIM/TR、EXTEND/EX、BREAK/BR、JOIN/J、EXPLODE/X、"
                   "STRETCH/S、LENGTHEN/LEN、PEDIT/PE、SPLINEDIT/SPE、"
                   "GRIP_STRETCH/GRIP、GRIP_MOVE/GM、"
                   "GRIP_ROTATE/GR、GRIP_SCALE/GS、GRIP_MIRROR/GMI、FILLET/F、"
                   "CHAMFER/CHA、BLEND/BL、ALIGN/AL、ARRAYRECT/AR、"
                   "ARRAYPOLAR/AP、ARRAYPATH/PA、ARRAYEDIT/AE、OFFSET/O、ERASE/E；"
                   "闭合多段线布尔运算：UNION、INTERSECT、SUBTRACT、XOR、COMPLEMENT\n"
                   "注释：TEXT/T、DIMLINEAR/DLI、HATCH/H\n"
                   "视图：ZOOM EXTENTS/ZE、GRID ON/OFF、OSNAP ON/OFF、ORTHO ON/OFF\n"
                   "精确：SNAP ON/OFF、UNITS、ANGLEFORMAT\n"
                   "文件：NEW、OPEN、SAVE、IMPORTSVG/SVGIMPORT、"
                   "IMPORTBITMAP/BITMAPIMPORT/IMAGEIMPORT、DXFOUT、"
                   "RECOVER、AUTOSAVE、AUDIT\n\n"
                   "SVG：SVGFILL 独立生成线填充；SVGDEDUP UPPER "
                   "优先上层正序去重，SVGDEDUP LOWER 优先下层逆序去重。\n\n"
                   "图层：LAYER MERGECOLOR 合并同色图层；属性页修改实体颜色时会自动"
                   "建立独立颜色图层。\n\n"
                   "快捷键设置：帮助 → 修改快捷键，或输入 CUI、SHORTCUTS、KEYBOARD；"
                   "支持搜索、冲突检测、清除和恢复默认。\n\n"
                   "快捷键：Delete 删除选择集，Ctrl+A 全选，Esc 取消/清除选择，"
                   "Space/Enter 重复上一命令，F3 捕捉，F7 栅格，F8 正交，"
                   "F9 栅格捕捉，F11 对象追踪；"
                   "夹点拖动时 Space 循环拉伸/移动/旋转/缩放/镜像；命令行 Tab 补全、"
                   "Up/Down 浏览历史。\n\n"
                   "绘图命令启动后可输入绝对 X,Y、相对 @dx,dy 或相对极坐标 "
                   "@距离<角度；输入时视口实时预览。PLINE 可用 A/L 切换圆弧/直线、"
                   "C 闭合、U 放弃点；CIRCLE 支持 2P/3P/DIAMETER/TTR/TTT，ARC 支持 "
                   "CSE/SCE/SCA/CSA/SEA/SED/SER，"
                   "LINE 可用 C 闭合、U 放弃线段。"));
        });
    help_panel->addLargeAction(help_action);

    ribbon->setPanelToolButtonIconSize(QSize(28, 28), QSize(28, 28));
    ribbon->setCurrentIndex(1);
}

QAction* VpCadMainWindow::createToolAction(const QString& text, VpIconType icon_type,
                                           VpToolMode mode, const char* command_id)
{
    QAction* action = createAction(text, icon_type);
    registerShortcutAction(action, QString::fromLatin1(command_id));
    registerToolAction(action, mode);
    if (mode == VpToolMode::Text)
    {
        connect(action, &QAction::triggered, this, &VpCadMainWindow::beginTextCommand);
    }
    else
    {
        connect(action, &QAction::triggered, this,
                [this, mode]()
                {
                    m_workspace->viewport()->setToolMode(mode);
                });
    }
    return action;
}

void VpCadMainWindow::registerToolAction(QAction* action, VpToolMode tool_mode)
{
    action->setCheckable(true);
    m_tool_actions.emplace_back(static_cast<std::uint8_t>(tool_mode), action);
}

void VpCadMainWindow::updateToolButtonHighlight(VpToolMode current_mode)
{
    const std::uint8_t mode_byte = static_cast<std::uint8_t>(current_mode);
    for (const auto& entry : m_tool_actions)
    {
        entry.second->setChecked(entry.first == mode_byte);
    }
}

} // namespace Vp
