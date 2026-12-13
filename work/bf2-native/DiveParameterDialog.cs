using System;
using System.Drawing;
using System.Windows.Forms;

namespace BF2Patcher {
    internal sealed class DiveParameterDialog : Form {
        readonly NumericUpDown[] controls=new NumericUpDown[5];
        static readonly string[] labels={"作用时间（秒）","前冲速度倍率（×）","向上速度（m/s）","水平目标速度上限（m/s）","FOV 扩张（%）"};
        static readonly decimal[] minima={0.30m,1.00m,1.0m,10m,0m};
        static readonly decimal[] maxima={2.00m,6.00m,10.0m,60m,50m};
        static readonly decimal[] steps={0.05m,0.05m,0.1m,1m,1m};
        public DiveParameterDialog(Settings current){
            Text="跑动飞扑参数";Font=new Font("Microsoft YaHei UI",10);ClientSize=new Size(440,290);
            FormBorderStyle=FormBorderStyle.FixedDialog;StartPosition=FormStartPosition.CenterParent;
            MaximizeBox=MinimizeBox=false;
            var layout=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(15),ColumnCount=2,RowCount=6};
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,70));
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,30));
            decimal[] values={current.DiveDurationMs/1000m,current.DiveSpeedPercent/100m,
                current.DiveVerticalSpeedMilliMps/1000m,current.DiveMaxHorizontalSpeedMilliMps/1000m,current.DiveFovPercent};
            for(int i=0;i<controls.Length;i++){
                layout.RowStyles.Add(new RowStyle(SizeType.Absolute,40));
                layout.Controls.Add(new Label{Text=labels[i],AutoSize=true,Anchor=AnchorStyles.Left},0,i);
                var box=new ClickToEditNumericUpDown{Minimum=minima[i],Maximum=maxima[i],Increment=steps[i],
                    DecimalPlaces=i>=3?0:i==2?1:2,Value=values[i],Width=100,Anchor=AnchorStyles.Left};
                controls[i]=box;layout.Controls.Add(box,1,i);
            }
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute,45));
            var buttons=new FlowLayoutPanel{FlowDirection=FlowDirection.RightToLeft,Dock=DockStyle.Fill};
            var ok=new Button{Text="确定",DialogResult=DialogResult.OK,Width=85};
            var cancel=new Button{Text="取消",DialogResult=DialogResult.Cancel,Width=85};
            buttons.Controls.Add(ok);buttons.Controls.Add(cancel);layout.Controls.Add(buttons,0,5);
            layout.SetColumnSpan(buttons,2);Controls.Add(layout);AcceptButton=ok;CancelButton=cancel;
        }
        public void CopyTo(Settings target){
            target.DiveDurationMs=(int)(controls[0].Value*1000m);
            target.DiveSpeedPercent=(int)(controls[1].Value*100m);
            target.DiveVerticalSpeedMilliMps=(int)(controls[2].Value*1000m);
            target.DiveMaxHorizontalSpeedMilliMps=(int)(controls[3].Value*1000m);
            target.DiveFovPercent=(int)controls[4].Value;
            target.Validate();
        }
    }
}
