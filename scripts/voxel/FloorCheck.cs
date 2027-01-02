// Checks the scenery of generated floors for faults that show in the geometry, without the game's graphics.
//   scripts\Floor-Report.ps1 -Floors 2 -Count 4 -Layouts
//   csc /optimize /out:FloorCheck.exe scripts\voxel\FloorCheck.cs
//   FloorCheck <package>\game\models\scenery <runtime>\floor-report.jsonl.2-0.layout ...
//
// A floor is rebuilt from its tiles and models, one cell per map unit, with the faces the engine would draw:
// a model draws a side of a cell only when its own neighbour there is empty.
//   see-through  a ray from a player's eye enters something solid through a side nobody draws
//   hole         a ray from under a roof leaves the level upward
//   z-fight      a ray ends on a side that two things draw in the same place
//   walk-in      the middle of a player can stand inside a model
//   looks shut   ground a player can reach only by walking through a model
//   floating     model cells joined to no wall, floor or roof
//   buried       ground a player can reach where whatever stands in the middle of the tile is partly in a model
//   monster      a monster that appears partly in a wall or in a model
//   clipped      an object (barrel, lock, chest...) with part of its model inside a wall or inside scenery
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;

static class FloorCheck {
    const int Low=-112,High=256,Eye=9,Clear=246,Rays=700;
    static int W,H,CX,CY,CZ;
    // 16 cells cubed to a block. A cell: the owner in the low 16 bits, drawn sides above it, fought sides above those.
    static uint[][] blocks;
    static readonly int[,] Side={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    static readonly List<string> names=new List<string>();
    static int[,,] tiles;

    static readonly Dictionary<long,int> second=new Dictionary<long,int>(); // the other thing at a fought cell
    static long Key(int x,int y,int h) { return ((long)x<<32)|((long)y<<16)|(uint)(h-Low); }
    // How far each thing's cells sit off the grid: sides only fight if they lie in one plane.
    static readonly List<double[]> off=new List<double[]>();
    static int SamePlane(int a,int b) {
        int sides=0;
        for(int i=0;i<3;i++) { double d=Math.Abs(off[a][i]-off[b][i]); if(d<.1||d>.9)sides|=3<<(i*2); }
        return sides;
    }
    static double Part(double v) { return v-Math.Floor(v); }
    static uint Get(int x,int y,int h) {
        h-=Low; if(x<0||y<0||h<0||x>=W*16||y>=H*16||h>=High-Low)return 0;
        var b=blocks[((x>>4)*CY+(y>>4))*CZ+(h>>4)]; return b==null?0:b[((x&15)<<8)|((y&15)<<4)|(h&15)];
    }
    static void Add(int x,int y,int h,int owner,int drawn) {
        h-=Low; if(x<0||y<0||h<0||x>=W*16||y>=H*16||h>=High-Low)return;
        int n=((x>>4)*CY+(y>>4))*CZ+(h>>4); var b=blocks[n]??(blocks[n]=new uint[4096]);
        int at=((x&15)<<8)|((y&15)<<4)|(h&15); uint old=b[at];
        uint faces=(old>>16)&63,fought=(old>>22)&63;
        if((old&0xffff)!=0&&(old&0xffff)!=owner) {
            uint both=faces&(uint)drawn&(uint)SamePlane(owner,(int)(old&0xffff));
            if(both!=0) { fought|=both; second[Key(x,y,h+Low)]=(int)(old&0xffff); }
        }
        uint keep=(old&0xffff)==0||drawn!=0?(uint)owner:old&0xffff;
        b[at]=keep|((faces|(uint)drawn)<<16)|(fought<<22);
    }

    class Model { public int X,Y,Z; public byte[] cells; }
    static readonly Dictionary<int,Model> models=new Dictionary<int,Model>();
    static Model Load(string folder,int slot) {
        Model m; if(models.TryGetValue(slot,out m))return m;
        var b=File.ReadAllBytes(Path.Combine(folder,slot+".vox"));
        m=new Model{X=BitConverter.ToInt32(b,0),Y=BitConverter.ToInt32(b,4),Z=BitConverter.ToInt32(b,8)};
        m.cells=new byte[m.X*m.Y*m.Z]; Array.Copy(b,12,m.cells,0,m.cells.Length);
        return models[slot]=m;
    }
    static void Place(Model m,int owner,double cx,double cy,int eighths,double middle) {
        int turn=((eighths%8+8)%8)/2;
        double ex=turn%2==0?m.X:m.Y,ey=turn%2==0?m.Y:m.X;
        off.Add(new[]{Part(cx-ex/2),Part(cy-ey/2),Part(middle-m.Z/2.0)});
        for(int x=0;x<m.X;x++)for(int y=0;y<m.Y;y++)for(int z=0;z<m.Z;z++) {
            byte c=m.cells[(x*m.Y+y)*m.Z+z]; if(c==255)continue;
            double a=x+.5-m.X/2.0,b=y+.5-m.Y/2.0;
            for(int t=0;t<turn;t++) { double s=a; a=-b; b=s; }
            int drawn=0;
            if(c<254)for(int f=0;f<6;f++) {
                // The side of the world, turned back into the model's own.
                int dx=Side[f,0],dy=Side[f,1],dz=-Side[f,2];
                for(int t=0;t<turn;t++) { int s=dx; dx=dy; dy=-s; }
                int i=x+dx,j=y+dy,k=z+dz;
                if(i<0||j<0||k<0||i>=m.X||j>=m.Y||k>=m.Z||m.cells[(i*m.Y+j)*m.Z+k]==255)drawn|=1<<f;
            }
            Add((int)Math.Floor(cx+a),(int)Math.Floor(cy+b),(int)Math.Floor(middle+m.Z/2.0-z-.5),owner,drawn);
        }
    }

    // ---- The level's own tiles ----
    static bool Wall(int x,int y) { return x<0||y<0||x>=W||y>=H||tiles[x,y,1]!=0; }
    static bool Ground(int x,int y) { return !Wall(x,y)&&tiles[x,y,0]!=0; }
    static void Tiles() {
        int owner=names.Count; names.Add("the level's tiles"); off.Add(new double[3]);
        for(int x=0;x<W;x++)for(int y=0;y<H;y++) {
            if(tiles[x,y,1]!=0&&tiles[x,y,1]!=Clear) {
                bool[] open={x+1<W&&tiles[x+1,y,1]==0,x>0&&tiles[x-1,y,1]==0,y+1<H&&tiles[x,y+1,1]==0,y>0&&tiles[x,y-1,1]==0};
                for(int i=0;i<16;i++)for(int j=0;j<16;j++)for(int h=0;h<16;h++) {
                    int drawn=(open[0]&&i==15?1:0)|(open[1]&&i==0?2:0)|(open[2]&&j==15?4:0)|(open[3]&&j==0?8:0);
                    if(drawn!=0)Add(x*16+i,y*16+j,h,owner,drawn);
                }
            }
            if(tiles[x,y,1]==0) {
                if(tiles[x,y,0]!=0&&tiles[x,y,0]!=Clear)for(int i=0;i<16;i++)for(int j=0;j<16;j++)Add(x*16+i,y*16+j,-1,owner,16);
                if(tiles[x,y,2]!=0&&tiles[x,y,2]!=Clear)for(int i=0;i<16;i++)for(int j=0;j<16;j++)Add(x*16+i,y*16+j,16,owner,32);
            }
        }
    }

    // ---- Findings ----
    class Found { public int count,share; public string example; }
    static readonly Dictionary<string,Dictionary<string,Found>> findings=new Dictionary<string,Dictionary<string,Found>>();
    static void Report(string kind,string what,int x,int y,int h) {
        Dictionary<string,Found> of; if(!findings.TryGetValue(kind,out of))findings[kind]=of=new Dictionary<string,Found>();
        Found f; if(!of.TryGetValue(what,out f))of[what]=f=new Found{example=string.Format("tile {0},{1} height {2} on {3}",x/16,y/16,h,floorName)};
        f.count++;
    }
    static string floorName;
    static readonly bool Map=Environment.GetEnvironmentVariable("FLOORCHECK_MAP")!=null; // lists every buried tile

    // A point is inside a model when the four cells that meet there are all model: touching one is not.
    static int Inside(int x,int y,int h) {
        int found=0;
        for(int a=-1;a<=0;a++)for(int b=-1;b<=0;b++) { int v=(int)(Get(x+a,y+b,h)&0xffff); if(v<2)return 0; found=v; }
        return found;
    }

    // ---- Where players can be. Positions are every 2 units; a player is 8 wide. ----
    static bool[,] Reach(int sx,int sy,bool throughModels) {
        int nx=W*8,ny=H*8; var seen=new bool[nx,ny];
        Func<int,int,bool> free=(i,j)=>{
            int x=i*2,y=j*2;
            for(int a=-1;a<=1;a+=2)for(int b=-1;b<=1;b+=2)if(!Ground((x+(a<0?-4:3))/16,(y+(b<0?-4:3))/16))return false;
            if(!throughModels)for(int h=3;h<12;h+=2)if(Inside(x,y,h)>1)return false;
            return true;
        };
        var todo=new Queue<int>(); var first=new[]{sx*8+4,sy*8+4};
        if(!free(first[0],first[1]))return seen;
        seen[first[0],first[1]]=true; todo.Enqueue(first[0]*ny+first[1]);
        while(todo.Count>0) {
            int at=todo.Dequeue(),i=at/ny,j=at%ny;
            for(int d=0;d<4;d++) {
                int a=i+Side[d,0],b=j+Side[d,1];
                if(a<1||b<1||a>=nx-1||b>=ny-1||seen[a,b]||!free(a,b))continue;
                seen[a,b]=true; todo.Enqueue(a*ny+b);
            }
        }
        return seen;
    }

    static void Cast(double[] from,double[] d,bool roofed) {
        int x=(int)Math.Floor(from[0]),y=(int)Math.Floor(from[1]),h=(int)Math.Floor(from[2]);
        int[] step={Math.Sign(d[0]),Math.Sign(d[1]),Math.Sign(d[2])}; int[] cell={x,y,h};
        var next=new double[3]; var each=new double[3];
        for(int a=0;a<3;a++) {
            each[a]=d[a]==0?1e30:Math.Abs(1/d[a]);
            next[a]=d[a]==0?1e30:(d[a]>0?cell[a]+1-from[a]:from[a]-cell[a])*each[a];
        }
        string through=null; int tx=0,ty=0,th=0,rx=0,ry=0,rh=0; uint previous=0; bool rock=false;
        for(int n=0;n<1400;n++) {
            int axis=next[0]<next[1]?(next[0]<next[2]?0:2):(next[1]<next[2]?1:2);
            cell[axis]+=step[axis]; next[axis]+=each[axis];
            if(cell[2]<Low||cell[2]>=High||cell[0]<0||cell[1]<0||cell[0]>=W*16||cell[1]>=H*16) {
                // Down into the dark is what a drop looks like. Up from under a roof is a hole.
                if(through!=null)Report("see-through",through,tx,ty,th);
                else if(rock)Report("into rock","a ray passes over solid rock and out, at tile "+rx/16+","+ry/16,rx,ry,rh);
                else if(roofed&&step[2]>0&&cell[2]>=High)Report("hole","a ray from under a roof leaves over tile "+cell[0]/16+","+cell[1]/16,(int)from[0],(int)from[1],(int)from[2]);
                return;
            }
            // Above a wall tile there is nothing of the level's own, only what the floor's models put there.
            if(!rock&&cell[2]>=16&&cell[2]<200&&Wall(cell[0]/16,cell[1]/16)) { rock=true; rx=cell[0]; ry=cell[1]; rh=cell[2]; }
            uint v=Get(cell[0],cell[1],cell[2]);
            if(v==0) { previous=0; continue; }
            int face=axis*2+(step[axis]>0?1:0); // the side the ray comes in by
            if((v>>16&(1u<<face))!=0) {
                if(through!=null)Report("see-through",through,tx,ty,th);
                else if((v>>22&(1u<<face))!=0)Report("z-fight",names[(int)(v&0xffff)]+" and "+names[second[Key(cell[0],cell[1],cell[2])]],cell[0],cell[1],cell[2]);
                return;
            }
            // Coming in from empty space through a side that is not drawn: the eye sees what lies behind.
            if(previous==0&&through==null&&(v&0xffff)>1) { through=names[(int)(v&0xffff)]; tx=cell[0]; ty=cell[1]; th=cell[2]; }
            previous=v;
        }
    }

    // name sprite x y z yaw, then the model's own shift and scale
    static void Clipped(string[] shape,string[] a) {
        var n=a.Skip(3).Select(s=>double.Parse(s,CultureInfo.InvariantCulture)).ToArray();
        int X=int.Parse(shape[2]),Y=int.Parse(shape[3]),Z=int.Parse(shape[4]); string cells=shape[5];
        double cos=Math.Cos(n[3]),sin=Math.Sin(n[3]);
        int all=0,wall=0; var inModel=new Dictionary<int,int>();
        for(int x=0;x<X;x++)for(int y=0;y<Y;y++)for(int z=0;z<Z;z++) {
            if(cells[(x*Y+y)*Z+z]!='1')continue; all++;
            double u=n[4]+(x+.5-X/2.0)*n[7],v=n[5]+(y+.5-Y/2.0)*n[8],down=n[6]+(z+.5-Z/2.0)*n[9];
            int px=(int)Math.Floor(n[0]+u*cos-v*sin),py=(int)Math.Floor(n[1]+u*sin+v*cos),h=(int)Math.Floor(7.5-n[2]-down);
            if(h<0||h>=16)continue;
            if(Wall(px/16,py/16)) { wall++; continue; }
            int owner=(int)(Get(px,py,h)&0xffff);
            // What lies flat on the floor is walked over, not clipped.
            if(owner>1&&h>=2) { int c; inModel.TryGetValue(owner,out c); inModel[owner]=c+1; }
        }
        if(all==0)return;
        int tx=(int)n[0],ty=(int)n[1];
        Action<string,int> found=(what,count)=>{
            if(count<6)return;
            Report("clipped",a[1]+" (sprite "+a[2]+") in "+what,tx,ty,(int)(7.5-n[2]));
            var f=findings["clipped"][a[1]+" (sprite "+a[2]+") in "+what]; f.share=Math.Max(f.share,count*100/all);
        };
        found("a wall",wall);
        foreach(var pair in inModel)found(names[pair.Key],pair.Value);
    }

    // How much of a body, a square of this half width, is in a wall or a model, in percent.
    static int Buried(double cx,double cy,int half,out int owner) {
        int all=0,hit=0; owner=0;
        for(int x=-half;x<half;x++)for(int y=-half;y<half;y++)for(int h=3;h<13;h++) {
            int px=(int)Math.Floor(cx+x+.5),py=(int)Math.Floor(cy+y+.5),v=(int)(Get(px,py,h)&0xffff); all++;
            if(v>1||Wall(px/16,py/16)) { hit++; if(v>1)owner=v; }
        }
        return hit*100/all;
    }

    static void Floor(string models_,string layout) {
        floorName=Path.GetFileName(layout).Replace("floor-report.jsonl.","floor ").Replace(".layout","");
        var lines=File.ReadAllLines(layout).Select(l=>l.Split(' ')).ToList();
        var size=lines.First(a=>a[0]=="size"); W=int.Parse(size[1]); H=int.Parse(size[2]);
        var start=lines.First(a=>a[0]=="start"); int sx=int.Parse(start[1]),sy=int.Parse(start[2]);
        tiles=new int[W,H,3];
        foreach(var a in lines.Where(a=>a[0]=="tile"))for(int z=0;z<3;z++)tiles[int.Parse(a[1]),int.Parse(a[2]),z]=int.Parse(a[3+z]);
        second.Clear(); CX=W; CY=H; CZ=(High-Low+15)/16; blocks=new uint[CX*CY*CZ][];
        names.Clear(); names.Add("nothing"); off.Clear(); off.Add(new double[3]); Tiles();
        var inv=CultureInfo.InvariantCulture;
        foreach(var a in lines.Where(a=>a[0]=="model")) {
            int slot=int.Parse(a[1]); var m=Load(models_,slot);
            names.Add("model "+slot);
            // Two copies of one model are still two things that can fight.
            Place(m,names.Count-1,double.Parse(a[2],inv),double.Parse(a[3],inv),int.Parse(a[4]),int.Parse(a[5])/4.0);
        }

        var cellsOf=new Dictionary<int,string[]>();
        foreach(var a in lines.Where(a=>a[0]=="shape"))cellsOf[int.Parse(a[1])]=a;
        foreach(var a in lines.Where(a=>a[0]=="thing"))Clipped(cellsOf[int.Parse(a[2])],a);

        var open=Reach(sx,sy,true); var clear=Reach(sx,sy,false);
        for(int i=1;i<W*8;i++)for(int j=1;j<H*8;j++) {
            if(!open[i,j])continue;
            for(int h=4;h<11;h+=3) { int v=Inside(i*2,j*2,h); if(v>1) { Report("walk-in",names[v],i*2,j*2,h); break; } }
        }
        for(int x=0;x<W;x++)for(int y=0;y<H;y++) {
            int owner; if(!open[x*8+4,y*8+4])continue;
            int share=Buried(x*16+8,y*16+8,5,out owner); if(share<10)continue;
            Report("buried",names[owner],x*16,y*16,share);
            if(Map)Console.WriteLine("buried {0},{1} {2}% {3}",x,y,share,names[owner]);
        }
        foreach(var a in lines.Where(a=>a[0]=="monster")) {
            int owner; double x=double.Parse(a[2],inv),y=double.Parse(a[3],inv); int share=Buried(x,y,Math.Max(2,int.Parse(a[4])),out owner);
            if(share>=10) { Report("monster",a[1]+" in "+(owner>1?names[owner]:"a wall"),(int)x,(int)y,0); var f=findings["monster"][a[1]+" in "+(owner>1?names[owner]:"a wall")]; f.share=Math.Max(f.share,share); }
        }
        // A tile looks shut when players can stand on it but no clear way leads to any of it. From each such
        // tile, follow the ways that go through models until they meet clear ground: those models shut it.
        var todoShut=new Queue<int>(); var seen=new bool[W*8,H*8]; int behind=0,ny=H*8;
        for(int x=0;x<W;x++)for(int y=0;y<H;y++) {
            bool any=false,ok=false;
            for(int i=x*8;i<x*8+8;i++)for(int j=y*8;j<y*8+8;j++) { any|=open[i,j]; ok|=clear[i,j]; }
            if(!any||ok)continue;
            behind++;
            for(int i=x*8;i<x*8+8;i++)for(int j=y*8;j<y*8+8;j++)if(open[i,j]) { seen[i,j]=true; todoShut.Enqueue(i*ny+j); }
        }
        var across=new Dictionary<string,int[]>();
        while(todoShut.Count>0) {
            int at=todoShut.Dequeue(),i=at/ny,j=at%ny;
            for(int d=0;d<4;d++) {
                int a=i+Side[d,0],b=j+Side[d,1];
                if(a<1||b<1||a>=W*8-1||b>=H*8-1||!open[a,b]||seen[a,b])continue;
                if(clear[a,b]) {
                    for(int h=3;h<12;h+=2) { int v=Inside(i*2,j*2,h); if(v>1) { across[names[v]+" at tile "+i/8+","+j/8]=new[]{i*2,j*2,h}; break; } }
                    continue;
                }
                seen[a,b]=true; todoShut.Enqueue(a*ny+b);
            }
        }
        if(behind>0)foreach(var wall in across)Report("looks shut",behind+" tiles are behind models on "+floorName+", shut by "+wall.Key,wall.Value[0],wall.Value[1],wall.Value[2]);
        var directions=Enumerable.Range(0,Rays).Select(n=>{ double z=1-2*(n+.5)/Rays,r=Math.Sqrt(1-z*z),a=n*2.399963; return new[]{r*Math.Cos(a),r*Math.Sin(a),z}; }).ToArray();
        for(int x=0;x<W;x++)for(int y=0;y<H;y++) {
            int i=x*8+4,j=y*8+4; if(!open[i,j])continue;
            var eye=new[]{x*16+8.13,y*16+8.29,Eye+.41};
            if((Get((int)eye[0],(int)eye[1],Eye)&0xffff)>1)continue; // inside a model // reported as walk-in
            bool roofed=tiles[x,y,2]==Clear;
            foreach(var d in directions)Cast(eye,d,roofed);
        }

        var joined=new HashSet<long>(); var todo=new Stack<long>();
        Func<int,int,int,long> key=Key;
        for(int n=0;n<blocks.Length;n++)if(blocks[n]!=null)for(int c=0;c<4096;c++) {
            if((blocks[n][c]&0xffff)==0)continue;
            int x=(n/CZ/CY)*16+(c>>8),y=(n/CZ%CY)*16+(c>>4&15),h=(n%CZ)*16+(c&15)+Low;
            // Rock faces that go down into the dark stand on the bottom of it.
            // What is inside a wall is held by it.
            if((blocks[n][c]&0xffff)!=1&&h>-48&&!(h>=0&&h<16&&Wall(x/16,y/16)))continue;
            todo.Push(key(x,y,h)); joined.Add(key(x,y,h));
        }
        while(todo.Count>0) {
            long k=todo.Pop(); int x=(int)(k>>32),y=(int)(k>>16&0xffff),h=(int)(k&0xffff)+Low;
            for(int f=0;f<6;f++) {
                int a=x+Side[f,0],b=y+Side[f,1],c=h+Side[f,2];
                if(Get(a,b,c)!=0&&joined.Add(key(a,b,c)))todo.Push(key(a,b,c));
            }
        }
        for(int n=0;n<blocks.Length;n++)if(blocks[n]!=null)for(int c=0;c<4096;c++) {
            uint v=blocks[n][c]; if((v&0xffff)<2||(v>>16&63)==0)continue;
            int x=(n/CZ/CY)*16+(c>>8),y=(n/CZ%CY)*16+(c>>4&15),h=(n%CZ)*16+(c&15)+Low;
            if(!joined.Contains(key(x,y,h)))Report("floating",names[(int)(v&0xffff)],x,y,h);
        }
        blocks=null;
    }

    static int Main(string[] args) {
        if(args.Length<2) { Console.Error.WriteLine("FloorCheck <scenery folder> <layout>..."); return 2; }
        foreach(string layout in args.Skip(1))Floor(args[0],layout);
        foreach(string kind in new[]{"see-through","into rock","hole","walk-in","looks shut","z-fight","floating","buried","monster","clipped"}) {
            Dictionary<string,Found> of;
            if(!findings.TryGetValue(kind,out of)) { Console.WriteLine("{0}: none",kind); continue; }
            Console.WriteLine("{0}: {1} in {2} places",kind,of.Values.Sum(f=>f.count),of.Count);
            foreach(var pair in of.OrderByDescending(p=>p.Value.count).Take(kind=="clipped"?30:8))Console.WriteLine("    {0,8}  {1}  e.g. {2}{3}",pair.Value.count,pair.Key,pair.Value.example,pair.Value.share>0?", up to "+pair.Value.share+"% hidden":"");
        }
        return findings.Count>0?1:0;
    }
}
