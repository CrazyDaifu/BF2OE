using System;
using System.Drawing;
using System.Windows.Forms;

namespace BF2Patcher {
    internal sealed class JetpackParameterDialog : Form {
        readonly NumericUpDown[] controls = new NumericUpDown[7];
        static readonly string[] labels = {"燃料容量（秒）", "耗尽后等待（秒）", "地面回满（秒）", "上升强度（%）", "水平目标速度（m/s）", "转向响应（ms）", "主动速降加速度（m/s²）"};
        static readonly decimal[] minima = {2m, 0m, 0.5m, 90m, 5m, 100m, 15m};
        static readonly decimal[] maxima = {20m, 10m, 10m, 150m, 16m, 450m, 50m};
        static readonly decimal[] steps = {0.5m, 0.5m, 0.5m, 5m, 1m, 5m, 5m};
        public JetpackParameterDialog(Settings current) {
            Text="喷气背包参数";Font=new Font("Microsoft YaHei UI",10);ClientSize=new Size(390,370);
            FormBorderStyle=FormBorderStyle.FixedDialog;StartPosition=FormStartPosition.CenterParent;
            MaximizeBox=MinimizeBox=false;
            var layout=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(15),ColumnCount=2,RowCount=8};
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,65));layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,35));
            var values=new decimal[]{current.JetpackFuelMs/1000m,current.JetpackRechargeDelayMs/1000m,current.JetpackRechargeMs/1000m,
                current.JetpackRisePercent,current.JetpackHorizontalSpeed,current.JetpackTurnMs,current.JetpackFastFallAccel};
            for(int i=0;i<7;i++){
                layout.RowStyles.Add(new RowStyle(SizeType.Absolute,40));
                layout.Controls.Add(new Label{Text=labels[i],AutoSize=true,Anchor=AnchorStyles.Left},0,i);
                var box=new ClickToEditNumericUpDown{Minimum=minima[i],Maximum=maxima[i],Increment=steps[i],
                    DecimalPlaces=i<3?1:0,Value=values[i],Width=105,Anchor=AnchorStyles.Left};
                controls[i]=box;layout.Controls.Add(box,1,i);
            }
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute,48));
            var buttons=new FlowLayoutPanel{FlowDirection=FlowDirection.RightToLeft,Dock=DockStyle.Fill};
            var ok=new Button{Text="确定",DialogResult=DialogResult.OK,Width=85};
            var cancel=new Button{Text="取消",DialogResult=DialogResult.Cancel,Width=85};
            buttons.Controls.Add(ok);buttons.Controls.Add(cancel);layout.Controls.Add(buttons,0,7);
            layout.SetColumnSpan(buttons,2);Controls.Add(layout);AcceptButton=ok;CancelButton=cancel;
        }
        public void CopyTo(Settings target) {
            target.JetpackFuelMs=(int)(controls[0].Value*1000m);
            target.JetpackRechargeDelayMs=(int)(controls[1].Value*1000m);
            target.JetpackRechargeMs=(int)(controls[2].Value*1000m);
            target.JetpackRisePercent=(int)controls[3].Value;
            target.JetpackHorizontalSpeed=(int)controls[4].Value;
            target.JetpackTurnMs=(int)controls[5].Value;
            target.JetpackFastFallAccel=(int)controls[6].Value;
            target.Validate();
        }
    }
}
