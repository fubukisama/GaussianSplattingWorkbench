// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Evidence.h"
#include "SpzSmokeTest.h"

namespace matrix {
inline void popup(Evidence &e,QWidget &view,QPoint pos,const QString &id) {
  bool seen=false;
  QTimer dismiss;
  QObject::connect(&dismiss,&QTimer::timeout,&dismiss,[&] {
    auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
    if (!menu) return;
    seen=!menu->isEmpty(); e.picture(menu,id);
    QTest::keyClick(menu,Qt::Key_Escape);
  });
  dismiss.start(100);
  view.customContextMenuRequested(pos);
  dismiss.stop();
  e.check(seen && !QApplication::activePopupWidget(),id+"/open and escape");
}

inline void shell(Evidence &e,MainWindow &w) {
  auto *doc=w.findChild<WorkspaceDocument *>();
  auto *tree=w.findChild<QTreeWidget *>("projectTree");
  auto *tabs=w.findChild<QTabWidget *>();
  auto *tasks=w.findChild<QTableWidget *>("taskRecords");
  if(!e.check(doc && tree && tabs && tasks,"main controls present"))return;
  const auto before=doc->sceneCollectionJson();
  int n=0;
  for(auto *action:w.menuBar()->actions()){
    if(!action->isVisible() || !action->isEnabled() || !action->menu())continue;
    auto *menu=action->menu();
    menu->popup(w.menuBar()->mapToGlobal(w.menuBar()->actionGeometry(action).bottomLeft()));
    if(e.check(until([&]{return menu->isVisible();},500),"menu opens")) {
      e.picture(menu,"menu-"+QString::number(++n));
      QTest::keyClick(menu,Qt::Key_Escape);
    }
  }
  e.check(n>=6 && before==doc->sceneCollectionJson(),"all top menus reachable; no command triggered");
  for(const char *id:{"projectDock","inspectorDock","taskDock"}){
    auto *dock=w.findChild<QDockWidget *>(id);
    if (!e.check(dock && dock->isVisible(),QString(id)+"/visible"))continue;
    const auto area=w.dockWidgetArea(dock);
    dock->setFloating(true);
    QTest::qWait(140);
    e.check(dock->isFloating(),QString(id)+"/float");
    e.picture(dock,QString(id)+"-floating");
    dock->setFloating(false);
    dock->toggleViewAction()->trigger();
    e.check(!dock->isVisible(),QString(id)+"/close");
    dock->toggleViewAction()->trigger();
    QTest::qWait(120);
    e.check(dock->isVisible() && w.dockWidgetArea(dock)==area,QString(id)+"/redock");
  }
  runAction(w,"resetLayoutAction",e);
  QTest::qWait(220);
  e.picture(&w,"shell");
  if(auto *root=tree->topLevelItem(0)){
    root->setExpanded(true);
    for(int i=0;i<root->childCount();++i){
      auto *item=root->child(i);
      const auto kind=item->data(0,Qt::UserRole+1).toString();
      if(!QStringList{"dataset","reconstruction","tasks","scene"}.contains(kind))continue;
      tree->scrollToItem(item);
      popup(e,*tree,tree->visualItemRect(item).center(),"tree-"+kind);
    }
  }
  popup(e,*tasks,QPoint(8,8),"task-context");
  {
    Modal dialog(e,[&](QDialog *d){
      e.picture(d,"about");
      d->reject();
    });
    runAction(w,"aboutWorkbenchAction",e);
  }
  {
    Modal dialog(e,[&](QDialog *d){
      auto *box=qobject_cast<QMessageBox *>(d);
      if (e.check(box && box->objectName()=="exitConfirmationDialog" &&
                  box->defaultButton() && box->defaultButton()==box->escapeButton(),"safe exit default"))
        e.picture(box,"exit-cancel");
      QTest::keyClick(d,Qt::Key_Escape);
    });
    e.check(!w.close() && w.isVisible() && doc->sceneCollectionJson()==before,"cancel retains window and scene");
  }
  runAction(w,"nativeUpdateAction",e);
  auto *update=w.findChild<QDialog *>("nativeUpdateDialog");
  if(e.check(update && until([&]{return update->isVisible();},800),"update dialog reachable")){
    e.picture(update,"updates");
    update->reject();
  }
}

inline void narrowTools(Evidence &e,MainWindow &w,QToolBar *bar,QAction *lock) {
  auto *vp=w.findChild<NativeViewport *>();
  auto *doc=w.findChild<WorkspaceDocument *>();
  const auto original=doc->sceneCollectionJson();
  const auto scale=w.findChild<QAction *>("autoUiScaleAction");
  if(scale)scale->trigger();
  w.resize(1050,730);
  QTest::qWait(360);
  const auto capture=[&](QAction *a, const QString &key) {
    auto *button=qobject_cast<QToolButton *>(bar->widgetForAction(a));
    if(!e.check(button && a->isEnabled() && a->isCheckable() && !a->text().isEmpty() &&
                !a->toolTip().isEmpty() && button->toolTip()==a->toolTip(),key+"/full tooltip"))return;
    const bool originalState=a->isChecked();
    const auto press=[&](const QString &step) {
      const bool before=a->isChecked();
      const auto exposed=[&] {
        return button->isVisible() && button->isEnabled() && bar->rect().contains(button->geometry()) &&
               button->visibleRegion().contains(button->rect().center());
      };
      QString route;
      if (exposed()) {
        route="direct";
        e.picture(bar,step,false);
        QTest::mouseClick(button,Qt::LeftButton);
      } else {
        auto *more=bar->findChild<QToolButton *>("qt_toolbar_ext_button");
        if(!e.check(more && more->isVisible() && more->isEnabled(),step+"/overflow available"))return false;
        // The extension can open a modal popup or animate a second toolbar row.
        // Poll in both event loops and click only the exposed, intended action.
        QElapsedTimer elapsed;
        QTimer probe;
        QObject::connect(&probe,&QTimer::timeout,&probe,[&]{
          QPointer<QMenu> menu=more->menu();
          if (elapsed.elapsed()>2000) {
            probe.stop();
            if (menu && menu->isVisible()) menu->close();
          } else if(menu && menu->isVisible()) {
            const QRect item=menu->actionGeometry(a);
            if(item.isEmpty() || menu->actionAt(item.center())!=a) return;
            probe.stop();
            route="menu";
            e.picture(menu,step,false);
            QTest::mouseClick(menu,Qt::LeftButton,Qt::NoModifier,item.center());
            if (menu && menu->isVisible()) menu->close();
          } else if (exposed()) {
            probe.stop();
            route="expanded";
            e.picture(bar,step,false);
            QTest::mouseClick(button,Qt::LeftButton);
          }
        });
        elapsed.start();
        probe.start(25);
        QTest::mouseClick(more,Qt::LeftButton);
        until([&]{return !probe.isActive();},2500);
        probe.stop();
        if(more->isChecked() && !more->menu()) QTest::mouseClick(more,Qt::LeftButton);
      }
      const bool toggled=!route.isEmpty() && until([&]{return a->isChecked()!=before;},1000);
      qInfo() << "NARROW_CONTROL" << step << "route" << route << "before" << before << "after" << a->isChecked();
      return toggled && (a!=lock || vp->editToolsLocked()==a->isChecked());
    };
    if (!e.check(press(key+"-target"),key+"/state toggled")) return;
    if (!e.check(press(key+"-return"),key+"/second click toggled back")) return;
    e.check(a->isChecked()==originalState && doc->sceneCollectionJson()==original,
            key+"/restored without changing scene");
  };
  e.check(w.size()==QSize(1050,730),"original narrow window size");
  e.picture(&w,"narrow-loaded");
  capture(lock,"lock");
  e.check(!vp->editToolsLocked(),"editor restored");
  const auto label=QCoreApplication::translate("Workbench","仅选择可见点");
  QAction *visible=nullptr;
  for(auto *a:bar->actions())if(a->text()==label)visible=a;
  if(!e.check(visible!=nullptr,"visible selection text"))return;
  capture(visible,"visible");
  // Even if the adaptive toolbar now fits this command at 1050, exercise
  // the actual overflow route as well on the same test-owned window.
  auto *render=w.findChild<QToolBar *>("renderToolbar");
  auto *edit=w.findChild<QToolBar *>("editToolbar");
  if (!e.check(render && edit,"toolbar row available"))return;
  const auto width=render->minimumSizeHint().width()+bar->minimumSizeHint().width()+
                   edit->minimumSizeHint().width()+24;
  w.setFixedWidth(width);
  if (!e.check(until([&]{return !bar->widgetForAction(visible)->isVisible();},1500),
               "visible-only action initially in overflow"))return;
  capture(visible,"overflow");
  e.check(!vp->editToolsLocked() && doc->sceneCollectionJson()==original,"narrow controls preserve editor and scene");
}

inline void gestures(Evidence &e,MainWindow &w,QTemporaryDir &temp,bool narrowOnly=false) {
  auto *vp=w.findChild<NativeViewport *>();
  auto *doc=w.findChild<WorkspaceDocument *>();
  const auto ply=temp.filePath(QStringLiteral("壱号墳 · 北側 · inspection A · 测量模型 001.ply"));
  QByteArray payload="ply\nformat ascii 1.0\ncomment units m\nelement vertex 1600\nproperty float x\nproperty float y\nproperty float z\nend_header\n";
  for(int i=0;i<1600;++i)
    payload+=QByteArray::number(i%40)+' '+QByteArray::number(i/40)+' '+QByteArray::number(i%7)+"\n";
  if(!e.check(vp && doc && writeNew(ply,payload) && w.importSceneFile(ply) &&
             until([&]{return vp->hasEditableScene() && vp->selectableModelAvailable();},15000),
             "owned editable model loaded"))return;
  const auto collection=doc->sceneCollectionJson();
  auto *lock=command(w,"lockEditToolsAction",e);
  auto *spin=w.findChild<QSpinBox *>("brushRadiusSpin");
  auto *tools=w.findChild<QToolBar *>("selectionToolbar");
  if(!e.check(lock && spin && tools,"selection UI is present"))return;
  if(!lock->isChecked())lock->trigger();
  QTest::qWait(120);
  e.picture(vp,"observation",false);
  e.check(vp->editToolsLocked() && vp->observationTrackballVisible(),"trackball visible in locked inspection");
  lock->trigger();
  QTest::qWait(180);
  if(!e.check(!vp->editToolsLocked() && vp->hasEditableScene(),"unlocked editing"))return;
  if(narrowOnly){narrowTools(e,w,tools,lock);return;}
  e.picture(&w,"loaded");
  if (auto *tree=w.findChild<QTreeWidget *>("projectTree")) {
    for(QTreeWidgetItemIterator it(tree);*it;++it) {
      if((*it)->data(0,Qt::UserRole+2).toString()!=doc->activeSceneId())continue;
      tree->scrollToItem(*it);
      popup(e,*tree,tree->visualItemRect(*it).center(),"tree-model");
      break;
    }
  }
  auto *access=QAccessible::queryAccessibleInterface(spin);
  e.check(access && access->text(QAccessible::Name)==QCoreApplication::translate("Workbench","笔刷半径"),
          "brush accessible name");
  int modeIndex=0;
  for(auto mode:{TransformGizmoMode::Move,TransformGizmoMode::Rotate,TransformGizmoMode::Scale,TransformGizmoMode::Transform}){
    vp->selectModel(); vp->setModelGizmoMode(mode);
    QTest::qWait(80);
    e.check(vp->modelSelected() && vp->modelGizmoMode()==mode,"model gizmo mode "+QString::number(modeIndex));
    e.picture(vp,"gizmo-"+QString::number(modeIndex++),false);
  }
  const auto mouse=[&](QEvent::Type type,const QPoint &pos){
    QMouseEvent event(type,QPointF(pos),QPointF(vp->mapToGlobal(pos)),
       type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
       type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(vp,&event);
  };
  for(const QString &key:{QString("Shift+R"),QString("L"),QString("B")}) {
    QAction *action=nullptr;
    for(auto *a:tools->actions())if(a->shortcut()==QKeySequence(key))action=a;
    if(!e.check(action && action->isEnabled(),"gesture available "+key))continue;
    action->trigger();
    if(key=="B" && e.check(spin->isEnabled(),"brush radius enabled in brush mode")){
      const int radius=spin->value();
      spin->setFocus();
      QTest::keyClick(spin,Qt::Key_Up);
      e.check(spin->value()==radius+4,"brush keyboard increment");
      QTest::keyClick(spin,Qt::Key_Down);
      e.check(spin->value()==radius,"brush keyboard restore");
      vp->setFocus();
    }
    const QPoint center=vp->rect().center();
    const QPoint end=center+QPoint(50,45);
    mouse(QEvent::MouseButtonPress,center-QPoint(54,49));
    mouse(QEvent::MouseMove,center+QPoint(45,-36));
    mouse(QEvent::MouseMove,end);
    e.picture(vp,key=="B"?"brush":key=="L"?"lasso":"rectangle",false);
    // Cancelling via the actual inspection action must not apply deletion.
    vp->setInteractionMode(NativeViewport::InteractionMode::Inspect);
    mouse(QEvent::MouseButtonRelease,end);
    e.check(!vp->hasUnsavedSceneEdits() && doc->sceneCollectionJson()==collection,"cancel gesture "+key);
  }
  vp->clearSelection(); vp->invertSelection(); vp->deleteSelection();
  e.check(vp->hasUnsavedSceneEdits(),"fixture deletion pending");
  vp->undoEdit();
  e.check(!vp->hasUnsavedSceneEdits(),"undo deletion");
  vp->redoEdit();
  e.check(vp->hasUnsavedSceneEdits(),"redo deletion");
  vp->undoEdit(); vp->clearSelection();
  e.check(!vp->hasUnsavedSceneEdits() && bytes(ply)==payload && doc->sceneCollectionJson()==collection,
          "source and transform preserved");
}
} // namespace matrix
