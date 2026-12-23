// Drive the two-player game through base destruction, instructions and a solo restart.
function replayKey(k){
    var f=main.g_systimer;
    if(f>=1390)return k==48 && f>=1464;
    if(k==80)return f==165 || f==181;
    if(k==73 || k==87)return f>=145 && f<160;
    if(k==48 || k==49)return (f>=151 && f<218) || (k==48 && f>=252 && f<310);
    if(k==76)return (f>=215 && f<230) || f==252;
    if(k==75)return f>=236 && f<252;
    return false;
}
// Steer the second game's lead enemy into the firing lane via its own AI.
function stableRandom(){
    var f=main.g_systimer;
    if(f==1459)return 0.98;
    if(f==1502)return 0.97;
    if(f==1515||f==1760)return 0.1;
    return 0.5;
}
var rows=[];
var events=[];
function recordSound(id){events.push(id);return this.originalSound(id);}
function probe(){
    var f=main.g_systimer;
    var g=glb.gm;
    if(f==1){
        ASSetPropFlags(Key,"isDown",0,7);
        ASSetPropFlags(Math,"random",0,7);
        Key.isDown=replayKey;
        Math.random=stableRandom;
        g.originalSound=g.PlaySnd;
        g.PlaySnd=recordSound;
    }
    if(f==70)mc_Menu.btn_Go2p.onRelease();
    if(f==370)mc_Menu.btn_Goinstructions.onRelease();
    if(f==390)mc_Instructions.btn_Goback.onRelease();
    if(f==410)mc_Menu.btn_Go1p.onRelease();
    // Separate fixture: jump to the last map and then to its last tally tick.
    // The AS game still controls enemy spawning, tally, bonus and all transitions.
    if(f==491){g.plycnt=2; g.level=70; glb.loadlevel(70);}
    if(f==540){
        g.act.endtimer=499;
        g.player[0].killcnt=[8,4,0,0]; g.player[0].score=23400;
        g.player[1].killcnt=[0,2,3,3]; g.player[1].score=16700;
    }
    if(f==1300)mc_End.btn_SkipEnd.onRelease();
    if(f==1390)mc_Menu.btn_Go1p.onRelease();
    events=[];
    glb.update();
    var p=g.player[0];
    var e=g.enemy[0];
    var b=p.bullets[0];
    var log=[f,_root._currentframe,mc_Logo._currentframe,mc_Menu._currentframe,mc_Start._currentframe,mc_Start.mc_Curtain1._currentframe,mc_Start.mc_Curtain2._currentframe,mc_Play._currentframe,mc_Play.mc_GamePause._currentframe,g.act.gamtimer,main.realx(p.ps),main.realy(p.ps),p.pic.mc._currentframe,p.pic.mc.clp_Shell._currentframe,main.realy(e.ps),e.pic.mc._currentframe,b.isEnabled,main.realy(b.ps),b.pic.mc._currentframe,p.score];
    log.push(main.realx(e.ps),main.realx(b.ps),g.act.apr_num,g.act.ovrtimer,g.act.endtimer,p.life,p.sht_lev,p.hattime,g.level,g.savdat.hiscore);
    rows.push(log.join(",")+"|"+events.join(","));
    if(f%20==0 && f<=1800){send("states",rows.join(";"));rows=[];}
    if(f==1||f==10||f==45||f==71||f==122||f==277||f==540||f==1220||f==1301||f==1360)shot("frame"+f);
    if(f==25||f==55||f==66||f==76||f==95||f==119||f==130||f==144||f==155||f==170||f==195||f==229)shot("frame"+f);
    if(f==123||f==237||f==255||f==266||f==284||f==302||f==330||f==365||f==382||f==405||f==482)shot("frame"+f);
    if(f==492||f==517||f==539||f==541||f==600||f==800||f==880||f==990||f==1235||f==1299||f==1304||f==1330||f==1375)shot("frame"+f);
    if(f==416||f==1396||f==1462||f==1490||f==1505||f==1512||f==1518||f==1526||f==1538||f==1560||f==1768||f==1795)shot("frame"+f);
    if(f==1805)send("done",f);
}
