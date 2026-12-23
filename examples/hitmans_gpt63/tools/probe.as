// This runs in a separate SWF8 container. The SWF6 game loads unchanged.
var clock = 0;
var mc = createEmptyMovieClip("movie",1);
mc._lockroot = true;
mc.loadMovie("original.swf");
function replay(k) {
    if(k==39) return clock>=600 && clock<696;
    if(k==40) return clock>=604 && clock<608;
    if(k==65) return clock>=694 && clock<780 && (clock%9)<4;
    if(k==83) return clock>=780 && clock<855 && (clock%10)<4;
    return false;
}
function report(name,info,picture) {
    var v = new LoadVars();
    v.info = info;
    if(picture) {
        var im = new flash.display.BitmapData(640,480,false,0xcccccc);
        im.draw(mc);
        var rows = [];
        var last = 0;
        var count = 0;
        for(var y=0;y<480;y++) {
            for(var x=0;x<640;x++) {
                var p = im.getPixel32(x,y);
                if(p!=last) {
                    if(count>0) rows.push(count+":"+last);
                    count = 0;
                    last = p;
                }
                count++;
            }
        }
        rows.push(count+":"+last);
        v.pixels = rows.join(",");
        im.dispose();
    }
    v.sendAndLoad("PROBE_URL"+name,new LoadVars(),"POST");
}
function record() {
    if(mc._currentframe<1 || mc.getBytesTotal()<=10) return;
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
        report("f"+f,info.join(","),true);
    }
    if(f==2890) report("done",f,false);
}
onEnterFrame = record;
