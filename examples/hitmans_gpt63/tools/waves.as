// Branch coverage, not input-only playback. Use the original spawn, scrolling
// and death functions rather than writing checkpoint or enemy-count variables.
var endingReported = false;
var endingTick = 0;
function waveRecord() {
    if(mc._currentframe<1 || mc.getBytesTotal()<=10) return;
    pump();
    clock++;
    if(clock==10) mc.gotoAndStop("level1");
    if(clock<351) return;
    var step=clock-351;
    var cp=Math.floor(step/190);
    var g=mc.game;
    if(cp<11 && step%190==0) {
        for(var n=0;n<350;n++) {
            g.f_Scroll(8,false);
            if(g.checkpoint_x==g.limit_bottomright.x) break;
        }
        g.f_SetXY(g.dude1,220-g._x,g.dude1.y);
        if(cp==1) {
            for(var j=0;j<3;j++) g.f_PunchHorse(g.object5);
        }
    }
    if(cp<11 && step%190==100) {
        var count=0;
        for(var i=1;i<=g.total_kids;i++) if(g["kid"+i]!=undefined) count++;
        capture("f"+cp,[mc._currentframe,g.checkpoint,g.kills_goal,g._x,count].join(","));
        for(var i=1;i<=g.total_kids;i++) {
            var k=g["kid"+i];
            if(k!=undefined) {
                k.health=0;
                k.gotoAndStop("hitground1");
            }
        }
    }
    if(!endingReported && cp>=11 && mc._currentframe==5 && mc.end!=undefined && mc.end._currentframe==119) {
        capture("f11",mc._currentframe);
        endingReported = true;
        endingTick = clock;
    }
    if(endingReported && clock>=endingTick+10) sendReport("done",clock);
}
onEnterFrame=waveRecord;
