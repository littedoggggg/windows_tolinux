// Packed layout matches shader/XPUshared.h Quad: patch ID, x10, y10, depth4, a4, b4.
struct Leaf { uint patchId; uint depth; uint flags; uint tile; int xy[12]; uint edge; uint padding; };
uint edgeIndex(uint t) {
    const uint e[4]=uint[4](0u,1u,3u,2u);
    return e[t&3u];
}
uvec2 packQuad(uint id,int x,int y,int depth,int aDepth,int bDepth) {
    return uvec2(id,uint(x)|(uint(y)<<10u)|(uint(depth)<<20u)|
                    (uint(aDepth)<<24u)|(uint(bDepth)<<28u));
}
Leaf expandQuad(uint id,int x,int y,int depth,int aDepth,int bDepth) {
    uint tile=uint(((y&1)<<1)|(x&1)),e=edgeIndex(tile);
    Leaf l;
    l.patchId=id;l.depth=uint(depth);l.flags=0u;l.tile=tile;l.edge=e;l.padding=0u;
    for(int i=0;i<12;i++) l.xy[i]=0;
    l.xy[0]=x;l.xy[1]=y;l.xy[2]=x+1;l.xy[3]=y;
    l.xy[4]=x;l.xy[5]=y+1;l.xy[6]=x+1;l.xy[7]=y+1;
    int a[2]=int[2](x,y),axis=1-int(e&1u);
    if(aDepth+1<depth) {
        int delta=depth-aDepth;
        a[axis]=((a[axis]>>delta)+int(tile&1u))<<delta;
        if(a[axis]!=(axis==0?x:y)) {
            a[int(e&1u)]+=int(tile>>1);
            l.flags|=1u;l.xy[8]=a[0];l.xy[9]=a[1];
        }
    }
    if(bDepth<depth) {
        int b[2]=int[2](x,y),delta=depth-bDepth;
        b[1-int(e&1u)]+=int(tile&1u);
        b[int(e&1u)]=((b[int(e&1u)]>>delta)+1-int(tile>>1))<<delta;
        l.flags|=2u;l.xy[10]=b[0];l.xy[11]=b[1];
    }
    return l;
}
Leaf unpackQuad(uvec2 q) {
    return expandQuad(q.x,int(q.y&1023u),int((q.y>>10u)&1023u),
                      int((q.y>>20u)&15u),int((q.y>>24u)&15u),int(q.y>>28u));
}
