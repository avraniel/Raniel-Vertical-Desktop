using System;
using System.IO;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
public static class TrayArt {
 static Color Hex(string color){ return ColorTranslator.FromHtml("#"+color); }
 static Bitmap Draw(int n) {
  using(var large=new Bitmap(n*6,n*6))
  using(var g=Graphics.FromImage(large)){
   g.SmoothingMode=SmoothingMode.AntiAlias;
   g.ScaleTransform(n*6f/32,n*6f/32);
   string[] a={"94FFDC","69DEFF","AA9AFF"}, b={"18DDB5","2687FA","6944ED"};
   float stroke=n<=20?1.85f:1.55f;
   using(var pen=new Pen(Hex("101D39"),stroke)){
    pen.LineJoin=LineJoin.Round;
    for(int i=2;i>=0;i--){
     float y=1.6f+i*7.1f;
     using(var p=new GraphicsPath()){
      p.AddBezier(14.4f,y+.35f,15.4f,y-.15f,16.6f,y-.15f,17.6f,y+.35f);
      p.AddLine(29.4f,y+6.05f,29.4f,y+6.05f);
      p.AddBezier(29.4f,y+6.05f,30.85f,y+6.72f,30.85f,y+7.98f,29.4f,y+8.65f);
      p.AddLine(17.6f,y+14.35f,17.6f,y+14.35f);
      p.AddBezier(17.6f,y+14.35f,16.6f,y+14.85f,15.4f,y+14.85f,14.4f,y+14.35f);
      p.AddLine(2.6f,y+8.65f,2.6f,y+8.65f);
      p.AddBezier(2.6f,y+8.65f,1.15f,y+7.98f,1.15f,y+6.72f,2.6f,y+6.05f);
      p.CloseFigure();
      using(var brush=new LinearGradientBrush(new PointF(10,y),new PointF(19,y+14.7f),Hex(a[i]),Hex(b[i]))) g.FillPath(brush,p);
      g.DrawPath(pen,p);
     }
    }
   }
   var result=new Bitmap(n,n);
   using(var dest=Graphics.FromImage(result)){
    dest.InterpolationMode=InterpolationMode.HighQualityBicubic;
    dest.PixelOffsetMode=PixelOffsetMode.Half;
    dest.DrawImage(large,new Rectangle(0,0,n,n));
   }
   return result;
  }
 }
 public static void Build(string dir){
  int[] sizes={16,20,24,28,32,40,48,64,96,128,256};
  using(var ico=new BinaryWriter(File.Create(Path.Combine(dir,"src","desktop.ico"))))
  using(var sheet=new Bitmap(440,184))
  using(var canvas=Graphics.FromImage(sheet)){
   canvas.Clear(Hex("151922")); canvas.FillRectangle(Brushes.WhiteSmoke,0,92,440,92);
   ico.Write((short)0); ico.Write((short)1); ico.Write((short)sizes.Length);
   int pos=6+16*sizes.Length, x=20;
   foreach(int n in sizes){
    using(var icon=Draw(n))
    using(var png=new MemoryStream()){
     icon.Save(png,ImageFormat.Png);
     byte[] bytes=png.ToArray();
     ico.Write((byte)n); ico.Write((byte)n); ico.Write((short)0); ico.Write((short)1); ico.Write((short)32);
     ico.Write(bytes.Length); ico.Write(pos);
     long here=ico.BaseStream.Position; ico.Seek(pos,SeekOrigin.Begin); ico.Write(bytes); pos+=bytes.Length; ico.Seek((int)here,SeekOrigin.Begin);
     if(n<=64){
      canvas.DrawImageUnscaled(icon,x,46-n/2); canvas.DrawImageUnscaled(icon,x,138-n/2); x+=n+18;
     }
    }
   }
   sheet.Save(Path.Combine(dir,"icon-preview.png"),ImageFormat.Png);
  }
 }
}
