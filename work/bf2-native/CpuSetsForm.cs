using System;
using System.ComponentModel;
using System.Drawing;
using System.Windows.Forms;
using System.Diagnostics;
namespace BF2Patcher {
    internal sealed class CpuSetsForm:Form {
        readonly CpuSetsController controller;
        readonly Label status=new Label{AutoSize=true};
        readonly TextBox detail=new TextBox{Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Vertical,Dock=DockStyle.Fill};
        readonly Button inspect=new Button{Text="读取状态",AutoSize=true},on=new Button{Text="开启",AutoSize=true},off=new Button{Text="关闭 / 恢复",AutoSize=true};
        bool busy;
        public CpuSetsForm(string selected) {
            if(!CpuSetsSupport.Available) {
                Text="AI 目标核避让（试用）";Font=new Font("Microsoft YaHei UI",10);ClientSize=new Size(620,130);StartPosition=FormStartPosition.CenterParent;
                Controls.Add(new Label{Text=CpuSetsSupport.UnavailableMessage,Dock=DockStyle.Fill,Padding=new Padding(18)});
                return;
            }
            controller=new CpuSetsController(selected);Text="AI 目标核避让（试用）";Font=new Font("Microsoft YaHei UI",10);ClientSize=new Size(820,520);StartPosition=FormStartPosition.CenterParent;
            var layout=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(15),ColumnCount=1,RowCount=4};
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute,78));layout.RowStyles.Add(new RowStyle(SizeType.Absolute,32));layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));layout.RowStyles.Add(new RowStyle(SizeType.Absolute,45));
            layout.Controls.Add(new Label{Text="运行中的 BF2 进程默认 CPU Sets 软避让；与现有迁核补丁配合使用。默认关闭，新游戏进程需重新开启。\r\n只支持当前已核验映像；首次调用可能需要管理员确认。暂无性能测试结果。",Dock=DockStyle.Fill},0,0);
            layout.Controls.Add(status,0,1);layout.Controls.Add(detail,0,2);
            var buttons=new FlowLayoutPanel{Dock=DockStyle.Fill};buttons.Controls.Add(inspect);buttons.Controls.Add(on);buttons.Controls.Add(off);
            var reports=new Button{Text="打开报告目录",AutoSize=true};buttons.Controls.Add(reports);layout.Controls.Add(buttons,0,3);Controls.Add(layout);
            inspect.Click+=(s,e)=>Run(controller.Inspect);on.Click+=(s,e)=>Run(controller.Enable);off.Click+=(s,e)=>Run(controller.Restore);
            reports.Click+=(s,e)=>Process.Start(new ProcessStartInfo(controller.ReportRoot){UseShellExecute=true});
            FormClosing+=(s,e)=>{if(busy){e.Cancel=true;UiLanguage.MessageBox(this,"正在等待工具完成，请稍候。活动收据会保留。");}};
            Shown+=(s,e)=>{if(controller.HasSession)Run(controller.Inspect);};Render();
        }
        void Render(){status.Text="实际状态："+controller.State;detail.Text=controller.Detail;inspect.Enabled=!busy;on.Enabled=!busy&&controller.CanEnable;off.Enabled=!busy&&controller.CanRestore;}
        void Run(Action action) {
            if(busy)return;busy=true;Render();status.Text="正在核验 / 操作，请等待工具报告……";
            var worker=new BackgroundWorker();worker.DoWork+=(s,e)=>action();worker.RunWorkerCompleted+=(s,e)=>{
                busy=false;Render();if(e.Error!=null)UiLanguage.MessageBox(this,e.Error.Message,"CPU Sets 状态未确认",MessageBoxButtons.OK,MessageBoxIcon.Warning);worker.Dispose();
            };worker.RunWorkerAsync();
        }
    }
}
