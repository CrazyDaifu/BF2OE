using System;using System.Drawing;using System.IO;using System.Windows.Forms;
namespace BF2Patcher {
 internal static class LensMarkerIllustration {
  internal const string ResourceName="lens-marker-help.png";
  internal static Bitmap Read(){using(Stream stream=typeof(LensMarkerIllustration).Assembly.GetManifestResourceStream(ResourceName)){if(stream==null)throw new InvalidDataException("镜片标记说明图缺失。");using(Image image=Image.FromStream(stream))return new Bitmap(image);}}
 }
 internal sealed class LensMarkerImageDialog:Form {
  readonly Bitmap source=LensMarkerIllustration.Read();
  readonly Panel canvas=new Panel{Name="lensMarkerImageCanvas",Dock=DockStyle.Fill,AutoScroll=true};
  readonly PictureBox picture=new PictureBox{Name="lensMarkerImageFull",SizeMode=PictureBoxSizeMode.StretchImage,Location=Point.Empty};
  readonly ComboBox zoom=new ClickToEditComboBox{Name="lensMarkerImageZoom",DropDownStyle=ComboBoxStyle.DropDownList,Width=100};
  bool fitting=true,disposed;
  internal LensMarkerImageDialog(){Text="镜片手动标记示例图";StartPosition=FormStartPosition.CenterParent;Size=new Size(1100,800);MinimumSize=new Size(420,300);
   var tools=new FlowLayoutPanel{Dock=DockStyle.Top,AutoSize=true,Padding=new Padding(6),WrapContents=true};
   tools.Controls.Add(new Label{Text="缩放",AutoSize=true,Margin=new Padding(3,7,3,3)});tools.Controls.Add(zoom);
   zoom.Items.AddRange(new object[]{"25%","50%","75%","100%","150%","200%"});zoom.SelectedIndex=3;
   var fit=new Button{Name="lensMarkerImageFit",Text="适应窗口",AutoSize=true};var actual=new Button{Name="lensMarkerImageActual",Text="原始大小",AutoSize=true};tools.Controls.Add(fit);tools.Controls.Add(actual);
   picture.Image=source;canvas.Controls.Add(picture);Controls.Add(canvas);Controls.Add(tools);
   zoom.SelectedIndexChanged+=(s,e)=>{fitting=false;SetScale(new[]{.25,.5,.75,1,1.5,2}[zoom.SelectedIndex]);};
   fit.Click+=(s,e)=>{fitting=true;Fit();};actual.Click+=(s,e)=>{if(zoom.SelectedIndex==3){fitting=false;SetScale(1);}else zoom.SelectedIndex=3;};
   canvas.ClientSizeChanged+=(s,e)=>{if(fitting)Fit();};Fit();
  }
  void SetScale(double scale){picture.Size=new Size(Math.Max(1,(int)Math.Round(source.Width*scale)),Math.Max(1,(int)Math.Round(source.Height*scale)));canvas.AutoScrollMinSize=picture.Size;}
  void Fit(){double scale=Math.Min((double)Math.Max(1,canvas.ClientSize.Width-SystemInformation.VerticalScrollBarWidth-4)/source.Width,(double)Math.Max(1,canvas.ClientSize.Height-SystemInformation.HorizontalScrollBarHeight-4)/source.Height);SetScale(Math.Min(1,scale));}
  protected override void OnShown(EventArgs e){Rectangle area=Screen.FromControl(Owner??this).WorkingArea;Size=new Size(Math.Min(Width,area.Width),Math.Min(Height,area.Height));base.OnShown(e);if(fitting)Fit();}
  protected override void Dispose(bool disposing){base.Dispose(disposing);if(disposing&&!disposed){disposed=true;source.Dispose();}}
 }
}
