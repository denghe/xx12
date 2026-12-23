// This runs in a separate SWF8 container. The SWF6 game loads unchanged.
// Each captured frame is drawn once into four 1920x1080 tiles (4.5 source pixels
// per stage pixel, 3840x2160 total, 16:9). Flash BitmapData tops out below 4K and
// a single script call may not run longer than 15 seconds, so the tiles keep the
// frozen pixels while later frames encode and POST one tile at a time.
var clock = 0;
var mc = createEmptyMovieClip("movie",1);
mc._lockroot = true;
var pendingName = "";
var pendingInfo = "";
var pendingTiles = [];
var pendingIndex = 0;
function sendReport(name,info) {
    var v = new LoadVars();
    v.name = name;
    v.info = info;
    v.sendAndLoad("PROBE_URLreport",new LoadVars(),"POST");
}
function snapshotTiles() {
    // Widescreen layout: the original 640-wide stage stays centered, edge HUD
    // groups move to the 16:9 viewport edges and screen fades widen to cover it.
    var margin = 106.6666667;
    var names = ["hud","combo_counter","go_arrow","hud1","hud2","hud3","hud4","hud5","hud6"];
    var savedX = [];
    for(var i=0;i<names.length;i++) {
        var clip = mc[names[i]];
        if(clip!=undefined) {
            var dx = margin;
            if(names[i]=="hud" || names[i]=="combo_counter") dx = -margin;
            savedX.push([clip,clip._x]);
            clip._x = clip._x + dx;
        }
    }
    var savedScale = [];
    var fader = mc.ending_fader;
    if(fader!=undefined) {
        savedScale.push([fader,fader._xscale]);
        fader._xscale = fader._xscale * 1.2;
    }
    var bg5 = mc.bg5;
    var bg1 = null;
    if(bg5!=undefined) {
        if(typeof mc.getInstanceAtDepth=="function") {
            bg1 = mc.getInstanceAtDepth(1);
            var fade = mc.getInstanceAtDepth(1097);
            if(fade!=undefined) {
                savedScale.push([fade,fade._xscale]);
                fade._xscale = fade._xscale * 1.2;
            }
        }
    }
    var tiles = [];
    for(var ti=0;ti<4;ti++) {
        var tx = (ti%2)*1920;
        var ty = Math.floor(ti/2)*1080;
        var im = new flash.display.BitmapData(1920,1080,false,0xcccccc);
        // The cloud backdrop only reaches right of the original stage; mirror
        // both backdrop copies behind the left margin before drawing the movie.
        if(bg5!=undefined) {
            var m3 = new flash.geom.Matrix();
            m3.a = -4.5; m3.b = 0; m3.c = 0; m3.d = 4.5;
            m3.tx = (-900+0.5)*4.5 + 480 - tx;
            m3.ty = 149*4.5 - ty;
            im.draw(bg5,m3);
            if(bg1!=undefined) {
                var m1 = new flash.geom.Matrix();
                m1.a = -4.5; m1.b = 0; m1.c = 0; m1.d = -4.5;
                m1.tx = (-900+0.5)*4.5 + 480 - tx;
                m1.ty = 446*4.5 - ty;
                im.draw(bg1,m1);
            }
        }
        var mat = new flash.geom.Matrix();
        mat.a = 4.5;
        mat.d = 4.5;
        mat.tx = 480 - tx;
        mat.ty = -ty;
        im.draw(mc,mat);
        tiles.push(im);
    }
    for(var i=0;i<savedX.length;i++) savedX[i][0]._x = savedX[i][1];
    for(var i=0;i<savedScale.length;i++) savedScale[i][0]._xscale = savedScale[i][1];
    return tiles;
}
function encodeRows(im) {
    var chunks = [];
    var cr = [];
    var clen = 0;
    for(var y=0;y<1080;y++) {
        var row = [];
        var last = im.getPixel(0,y);
        var count = 0;
        for(var x=0;x<1920;x++) {
            var p = im.getPixel(x,y);
            if(p!=last) {
                if(count>0) row.push(count+":"+last);
                count = 0;
                last = p;
            }
            count++;
        }
        row.push(count+":"+last);
        var rs = row.join(",");
        cr.push(rs);
        clen += rs.length+1;
        if(clen>700000) {
            chunks.push(cr.join(";"));
            cr = [];
            clen = 0;
        }
    }
    if(cr.length>0) chunks.push(cr.join(";"));
    return chunks;
}
function capture(name,info) {
    pendingName = name;
    pendingInfo = info;
    pendingTiles = snapshotTiles();
    pendingIndex = 0;
}
function pump() {
    if(pendingIndex>=pendingTiles.length) return;
    var ti = pendingIndex;
    var im = pendingTiles[ti];
    var chunks = encodeRows(im);
    im.dispose();
    pendingTiles[ti] = null;
    var nch = chunks.length;
    for(var j=0;j<nch;j++) {
        var v = new LoadVars();
        v.frame = pendingName;
        v.tile = ti;
        v.part = j;
        v.parts = nch;
        v.chunk = chunks[j];
        if(ti==0 && j==0) v.info = pendingInfo;
        v.sendAndLoad("PROBE_URLtile",new LoadVars(),"POST");
    }
    pendingIndex++;
}
mc.loadMovie("original.swf");
function replay(k) {
    if(k==39) return clock>=600 && clock<696;
    if(k==40) return clock>=604 && clock<608;
    if(k==65) return clock>=694 && clock<780 && (clock%9)<4;
    if(k==83) return clock>=780 && clock<855 && (clock%10)<4;
    return false;
}
function record() {
    if(mc._currentframe<1 || mc.getBytesTotal()<=10) return;
    pump();
    clock++;
    var f = clock;
    // Equivalent timeline destinations of Play, skip intro, Start.
    if(f==20) mc.instance1.gotoAndPlay(141);
    if(f==210) {
        for(var i in mc) if(mc[i]._totalframes==810) mc[i].gotoAndPlay("impatience");
    }
    if(f==310) {
        for(var i in mc) for(var j in mc[i]) mc[i][j].game_on.gotoAndPlay(2);
    }
    if(f==500) {
        mc.game.Key = new Object();
        mc.game.Key.isDown = replay;
    }
    // Explicit branch tests after the input replay. Do not count these as a playthrough.
    if(f==1010) {
        mc.game.kid1.health=0;
        mc.game.kid1.gotoAndStop("hitground1");
    }
    if(f==1130) {
        mc.game.dude1.health=0;
        mc.game.f_CheckDead(mc.game.dude1);
    }
    if(f==1370) mc.over.play();
    if(f==1790) mc.ending_fader.gotoAndPlay(2);
    if(f==2740) mc.end.play();
    if(f==10 || f==45 || f==100 || f==200 || f==300 || f==370 || f==450 || f==580 || f==640 || f==690 || f==700 || f==715 || f==730 || f==750 || f==775 || f==800 || f==820 || f==860 || f==920 || f==990 || f==1110 || f==1190 || f==1350 || f==1770 || f==1900 || f==2300 || f==2730 || f==2880) {
        var g=mc.game; var d=g.dude1; var k=g.kid1;
        var info=[mc._currentframe,g._x,g._y,g.checkpoint,g.kills_goal,d.x,d.y,d._currentframe,d.health,k.x,k.y,k.health,k._currentframe,g.combo_count,d.rage,d._xscale,d.body._currentframe,k.speed_x,k.speed_y];
        capture("f"+f,info.join(","));
    }
    if(f==2890) sendReport("done",f);
}
onEnterFrame = record;
