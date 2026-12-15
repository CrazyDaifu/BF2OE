using System;
using System.ComponentModel;
using System.IO;
using System.Windows.Forms;

namespace BF2Patcher {
    public sealed partial class MainForm {
        const int WorkspacePythonRow = -2;
        const string WorkspacePythonStock = "游戏自带 Python 2.3.4";
        const string WorkspacePythonPrivate = "私有 Python 2.7（可选）";
        const string WorkspacePythonUnknown = "待核对";
        const string WorkspacePythonTitle = "游戏 Python 版本";
        readonly Button workspacePythonRefresh=new Button{Name="workspacePythonRefresh",Text="重新核对 Python",AutoSize=true,
            Anchor=AnchorStyles.Left,Margin=new Padding(0,4,0,0),Visible=false};

        sealed class WorkspacePythonRead {
            internal long Generation;
            internal FeatureInspection Inspection;
            internal string Selected;
            internal bool Busy = true;
            internal PythonRuntimeRouteState Route;
            internal string Error;
        }

        sealed class WorkspacePythonChange {
            internal string Selected,ExpectedVersion,Message;
            internal bool Failed;
        }

        WorkspacePythonRead workspacePythonRead;
        WorkspacePythonChange workspacePythonChange;
        bool workspacePythonChoiceQueued;

        DataGridViewComboBoxCell CreateWorkspacePythonChoiceCell(){
            var cell=new DataGridViewComboBoxCell{
                DisplayStyle=DataGridViewComboBoxDisplayStyle.DropDownButton,DisplayMember="Text",ValueMember="Value",
                DataSource=new[]{new WorkspaceChoiceOption(WorkspacePythonStock),new WorkspaceChoiceOption(WorkspacePythonPrivate)}
            };
            cell.Style.NullValue=UiLanguage.Translate(WorkspacePythonUnknown);
            return cell;
        }

        bool IsCurrentWorkspacePythonRead(WorkspacePythonRead read){
            return read!=null&&read.Generation==TargetReadGeneration&&ReferenceEquals(read.Inspection,inspection)&&
                String.Equals(read.Selected,target.Text,StringComparison.Ordinal);
        }

        string WorkspacePythonChoice(){
            var read=workspacePythonRead;
            if(!IsCurrentWorkspacePythonRead(read)||read.Busy||read.Error!=null)return null;
            if(read.Route==PythonRuntimeRouteState.Enabled)return WorkspacePythonPrivate;
            if(read.Route==PythonRuntimeRouteState.Disabled)return WorkspacePythonStock;
            return null;
        }

        string WorkspacePythonDisk(){
            var read=workspacePythonRead;
            if(IsCurrentWorkspacePythonRead(read)&&read.Busy)return "正在核对…";
            return WorkspacePythonChoice()??WorkspacePythonUnknown;
        }

        void SyncWorkspacePythonRow(DataGridViewRow row){
            var choice=WorkspacePythonChoice();
            row.Cells[0].Value=UiLanguage.Translate(WorkspacePythonTitle);
            var disk=row.Cells[1];
            disk.Value=UiLanguage.Translate(WorkspacePythonDisk());
            disk.Style.ForeColor=disk.Style.SelectionForeColor=choice==WorkspacePythonPrivate?WorkspaceStatusEnabled:WorkspaceStatusDisabled;
            disk.ToolTipText=Convert.ToString(disk.Value);
            var cell=row.Cells[2];
            if(!Object.Equals(cell.Value,choice))cell.Value=choice;
            cell.ReadOnly=!CanManagePythonRuntime()||workspacePythonChoiceQueued;
            cell.ToolTipText=UiLanguage.Translate("选择版本后会单独检查并确认。");
        }

        void RefreshWorkspacePythonDetails(){
            var choice=WorkspacePythonChoice();
            var read=workspacePythonRead;
            bool readingVersion=IsCurrentWorkspacePythonRead(read)&&read.Busy;
            workspacePythonRefresh.Enabled=CanManagePythonRuntime()&&!workspacePythonChoiceQueued&&(read==null||!read.Busy);
            var change=workspacePythonChange;
            string resultText="选项 · 独立确认";
            var resultColor=WorkspaceCatalogMuted;
            if(change!=null&&String.Equals(change.Selected,target.Text,StringComparison.Ordinal)){
                if(change.Failed){resultText="切换未完成";resultColor=WorkspaceStatusBlocked;}
                else if(targetReadPending||targetReadBusy||readingVersion){resultText="已提交，正在回读";resultColor=WorkspaceCatalogAmber;}
                else if(choice==change.ExpectedVersion){resultText="切换完成，已核对版本";resultColor=WorkspaceStatusEnabled;}
                else{resultText="已提交，版本待核对";resultColor=WorkspaceCatalogAmber;}
            }else change=null;
            SetWorkspaceDetailHeader(UiLanguage.Translate(WorkspacePythonTitle),
                UiLanguage.Translate("磁盘方案 · ")+UiLanguage.Translate(WorkspacePythonDisk()),UiLanguage.Translate(resultText),
                choice==WorkspacePythonPrivate?WorkspaceStatusEnabled:WorkspaceStatusDisabled,resultColor);
            const string paragraph="\r\n\r\n";
            string explanation=UiLanguage.Translate("默认使用游戏自带的 Python 2.3.4。选择版本后，修改器会核对当前安装并单独确认。普通设置草稿可继续保留。")+paragraph+
                UiLanguage.Translate("私有 Python 2.7 启用后，同一 BF2.exe 进程内的模组会共用它。只有 Python 2.3 编译文件而没有源码的模组需要对应的 2.7 文件。")+paragraph+
                UiLanguage.Translate("切回游戏自带版本时，保留私有 2.7 缓存。");
            if(IsCurrentWorkspacePythonRead(read)&&!read.Busy){
                if(read.Error!=null)explanation+=paragraph+UiLanguage.Translate("磁盘状态待核对：")+UiLanguage.TranslateError(read.Error);
                else if(read.Route==PythonRuntimeRouteState.Conflict)
                    explanation+=paragraph+UiLanguage.Translate("磁盘运行时文件或加载路径待核对。选择目标版本可查看检查结果。");
            }
            details.Text=change==null||String.IsNullOrEmpty(change.Message)?explanation:UiLanguage.TranslateError(change.Message)+paragraph+explanation;
        }

        bool CanManagePythonRuntime(){
            return !IsDisposed&&!Disposing&&engine!=null&&!applyInProgress&&!targetReadPending&&!targetReadBusy&&
                !workspaceReadbackRequired&&!pythonManagementOpen&&targetExists&&String.Equals(Path.GetFileName(target.Text.Trim()),"BF2.exe",StringComparison.OrdinalIgnoreCase);
        }

        string WorkspacePythonExecutable(){
            return !String.IsNullOrEmpty(inspectedPhysicalPath)?inspectedPhysicalPath:target.Text.Trim();
        }

        void RequestWorkspacePythonStatus(bool refresh=false){
            if(workspaceGroup!=WorkspaceGroup.Resource||!CanManagePythonRuntime()||(!refresh&&IsCurrentWorkspacePythonRead(workspacePythonRead))||
                workspacePythonRead!=null&&workspacePythonRead.Busy)return;

            string executable=WorkspacePythonExecutable();
            var read=new WorkspacePythonRead{Generation=TargetReadGeneration,Inspection=inspection,Selected=target.Text};
            workspacePythonRead=read;
            SyncWorkspaceCatalogRow(WorkspacePythonRow);
            var worker=new BackgroundWorker();
            worker.DoWork+=(sender,args)=>args.Result=PythonRuntimeUpgradeService.ReadInstalledRoute(executable);
            worker.RunWorkerCompleted+=(sender,args)=>{
                worker.Dispose();
                read.Busy=false;
                if(IsDisposed||Disposing)return;
                if(!IsCurrentWorkspacePythonRead(read)){
                    RequestWorkspacePythonStatus();
                    return;
                }
                if(args.Error==null)read.Route=(PythonRuntimeRouteState)args.Result;
                else read.Error=args.Error.Message;
                SyncWorkspaceCatalogRow(WorkspacePythonRow);
            };
            worker.RunWorkerAsync();
        }

        void QueueWorkspacePythonChoice(string choice){
            if(workspacePythonChoiceQueued||!CanManagePythonRuntime()||
                (choice!=WorkspacePythonPrivate&&choice!=WorkspacePythonStock)||choice==WorkspacePythonChoice())return;
            workspacePythonChoiceQueued=true;
            string selected=target.Text;
            long generation=TargetReadGeneration;
            BeginInvoke(new Action(()=>{
                try{
                    if(generation==TargetReadGeneration&&selected==target.Text&&workspaceGroup==WorkspaceGroup.Resource&&CanManagePythonRuntime()&&
                        choice!=WorkspacePythonChoice())ManagePythonRuntime(choice==WorkspacePythonPrivate);
                }finally{
                    workspacePythonChoiceQueued=false;
                    SyncWorkspaceCatalogRow(WorkspacePythonRow);
                }
            }));
        }

        static Func<byte[],byte[]> MakePythonRouteBuilder(FeatureEngine reader,string executable,bool enable){
            return image=>{
                var binding=InstallationBinding.Read(executable);
                var input=PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,image);
                return reader.RebuildForPythonRoute(image,input,enable?PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding):null);
            };
        }

        void ManagePythonRuntime(bool install){
            string selected=target.Text;
            string executable=WorkspacePythonExecutable();
            long generation=TargetReadGeneration;
            var reader=engine;
            PendingTargetDraft pendingDraft=null;
            PythonRuntimeUpgradeDialog dialog=null;
            Exception error=null;
            workspacePythonChange=null;
            try{
                pendingDraft=CapturePendingTargetDraft();
                pythonManagementOpen=true;
                workspaceFeatureGrid.EndEdit();
                SyncWorkspaceCatalogRow(WorkspacePythonRow);
                dialog=new PythonRuntimeUpgradeDialog(executable,MakePythonRouteBuilder(reader,executable,false),
                    MakePythonRouteBuilder(reader,executable,true),install);
                UiLanguage.ShowDialog(dialog,this);
            }catch(Exception ex){error=ex;}
            finally{
                bool attempted=dialog!=null&&dialog.WriteAttempted;
                bool current=!IsDisposed&&!Disposing&&generation==TargetReadGeneration&&selected==target.Text;
                if(current&&(attempted||error!=null)){
                    workspacePythonChange=new WorkspacePythonChange{
                        Selected=selected,ExpectedVersion=install?WorkspacePythonPrivate:WorkspacePythonStock,
                        Message=error!=null?error.Message:dialog.ResultMessage,Failed=error!=null||dialog.ResultFailed
                    };
                }
                if(dialog!=null)dialog.Dispose();
                pythonManagementOpen=false;
                if(current){
                    if(attempted){
                        workspaceRecoveryDraft=pendingDraft;
                        workspaceReadbackRequired=true;
                        if(!backgroundTargets)ShowTargetLoading("正在重读游戏 Python 操作后的状态…");
                        ReloadTarget(pendingDraft);
                    }else RequestWorkspacePythonStatus();
                }
            }
        }
    }
}
