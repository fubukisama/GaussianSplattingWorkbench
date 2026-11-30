"""Observe the original failing Windows dialog driver, without changing Workbench product code.
Run only in the dedicated hosted diagnostic job. The same executable supports
the original setter sequence and an actual filename edit/button click.
"""
from pathlib import Path
import subprocess

file = Path("native/src/WorkspaceDropSmokeTest.cpp")
if subprocess.check_output(["git","hash-object","--",str(file)]).decode().strip() != "f14e124041a87a7a9c07239414a7f9409a55b87c":
    raise SystemExit("Diagnostic is only for the exact original UI witness")
src = file.read_text(encoding="utf-8")
def sub(old, replacement):
    global src
    if src.count(old) != 1:
        raise ValueError("Witness source changed: " + old[:60])
    src = src.replace(old, replacement)
sub("#include <QAbstractButton>", "#include <QAbstractButton>\n#include <QDialogButtonBox>\n#include <QLineEdit>\n#include <QJsonDocument>\n#include <QJsonArray>\n#include <QJsonObject>")
sub("bool selected=false,correctSuffix=false;int errors=0;QTimer drive;",
    '''bool selected=false,correctSuffix=false;int errors=0;QTimer drive;
    QJsonObject observation;const bool typed=qEnvironmentVariable("GSW_PORTABLE_QA_INPUT")=="typed";
    observation["typed"]=typed;observation["actionEnabled"]=save->isEnabled();
    observation["initialUntitled"]=doc->isUntitled();
    observation["initialWorking"]=doc->rootPath();''')
sub('dialog->setDirectory(files.absolutePath());dialog->selectFile(package);QMetaObject::invokeMethod(dialog,"accept",Qt::QueuedConnection);}',
    '''auto *editor=dialog->findChild<QLineEdit*>(QStringLiteral("fileNameEdit"));
        observation["filter"]=dialog->selectedNameFilter();observation["initialFiles"]=QJsonArray::fromStringList(dialog->selectedFiles());
        observation["initialEditor"]=editor?editor->text():"<missing>";observation["initialDir"]=dialog->directory().absolutePath();
        QObject::connect(dialog,&QDialog::accepted,&portableWindow,[&,dialog]{observation["accepted"]=QJsonArray::fromStringList(dialog->selectedFiles());});
        if(typed&&editor){
          dialog->setDirectory(files.absolutePath());editor->setFocus();editor->selectAll();editor->insert(QFileInfo(package).fileName());
          auto *buttons=dialog->findChild<QDialogButtonBox*>();auto *button=buttons?buttons->button(QDialogButtonBox::Save):nullptr;
          observation["saveButtonEnabled"]=button&&button->isEnabled();
          if(button&&button->isEnabled())QTimer::singleShot(0,button,&QPushButton::click);
          else QTimer::singleShot(0,dialog,&QDialog::reject);
        }else{
          dialog->setDirectory(files.absolutePath());dialog->selectFile(package);QMetaObject::invokeMethod(dialog,"accept",Qt::QueuedConnection);
        }
        observation["requestedEditor"]=editor?editor->text():"<missing>";
        observation["requestedFiles"]=QJsonArray::fromStringList(dialog->selectedFiles());
        QTimer::singleShot(5000,dialog,&QDialog::reject);
      }''')
sub("++errors;box->done(", '++errors;observation["modalError"]=box->windowTitle()+": "+box->text();box->done(')
sub("drive.start(25);save->trigger();drive.stop();",
    '''drive.start(25);save->trigger();drive.stop();
    observation["selected"]=selected;observation["correctSuffix"]=correctSuffix;observation["errors"]=errors;
    observation["actualFile"]=doc->projectFilePath();observation["expectedFile"]=package;
    observation["destinationEntries"]=QJsonArray::fromStringList(files.entryList(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot));
    observation["embeddedMatch"]=readBytes(doc->scenePath())==points;
    std::fprintf(stderr,"PORTABLE_DIALOG_OBSERVATION %s\\n",QJsonDocument(observation).toJson(QJsonDocument::Compact).constData());''')
file.write_text(src,encoding="utf-8")
