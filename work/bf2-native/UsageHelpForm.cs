using System.Drawing;using System.Windows.Forms;
namespace BF2Patcher {public sealed class UsageHelpForm:Form {
 public readonly string Message;
 public UsageHelpForm(string title,string message){Message=message;Text=title;Font=new Font("Microsoft YaHei UI",10);Size=new Size(600,250);MinimumSize=new Size(480,200);StartPosition=FormStartPosition.CenterParent;
  Controls.Add(new TextBox{Text=message,Multiline=true,ReadOnly=true,Dock=DockStyle.Fill,BorderStyle=BorderStyle.None,BackColor=SystemColors.Control,Margin=new Padding(16),ScrollBars=ScrollBars.Vertical});
 }
}}
