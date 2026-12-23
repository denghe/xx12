// Offline only: render the actual symbol timelines in the Adobe projector.
function spriteSheet(id,first,last,offset) {
    var mc = _root.attachMovie(id,"baking",500000);
    var im = new flash.display.BitmapData(384,48*Math.ceil((last-first+1)/8),true,0);
    for (var i=first;i<=last;i++) {
        mc.gotoAndStop(i);
        mc.clp_Shell._visible = false;
        var m = new flash.geom.Matrix();
        m.translate(16+48*((i-first)%8)+(offset<=3?offset/4:0),16+48*Math.floor((i-first)/8)+(offset>3?(offset-3)/4:0));
        im.draw(mc,m);
    }
    send(id+"_"+offset,mc._totalframes,im);
    im.dispose();
    mc.removeMovieClip();
}
function layer(id,mc,x,y) {
    var im = new flash.display.BitmapData(320,240,true,0);
    var m = new flash.geom.Matrix();
    m.translate(x,y);
    im.draw(mc,m);
    send(id,mc._currentframe,im);
    im.dispose();
}
function probe(){
    var f=main.g_systimer;
    var ids=["MtVoid","MtStone","MtGold","MtSea","MtIce","MtGrass","MtLairL","MtLairD","MsJLife","MsJStar","MsJStop","MsJCap","MsJTnt","MsJKing","Ms_Shell","MsBoom","MsP1","MsP2","MsBullet","MsStdtank","MsFasttank","MsCannontank","MsHugetank"];
    var last=[1,2,1,16,1,1,1,1,1,1,1,1,1,1,6,30,34,34,4,10,10,10,10];
    if(f==1)gotoAndStop(3);
    if(f<=23) spriteSheet(ids[f-1],1,last[f-1],0);
    if(f>=24 && f<=53) {
        var n=18+Math.floor((f-24)/6);
        spriteSheet(ids[n],1,last[n],1+(f-24)%6);
    }
    if(f==55)gotoAndStop(4);
    if(f>=56 && f<=65){mc_Menu.gotoAndStop(f-55);shot("menu"+(f-55));}
    if(f==66)gotoAndStop(5);
    if(f==67){layer("shell",mc_PShell,160,120);mc_Start.gotoAndStop(2);}
    if(f>=68 && f<=77){mc_Start.mc_Curtain1.gotoAndStop(f-67);layer("in"+(f-67),mc_Start,160,120);}
    if(f==78)mc_Start.gotoAndStop(4);
    if(f>=79 && f<=88){mc_Start.mc_Curtain2.gotoAndStop(f-48);layer("out"+(f-78),mc_Start,160,120);}
    if(f==90)gotoAndStop(6);
    if(f==91)shot("field");
    if(f==92)mc_Play.gotoAndStop(2);
    if(f>=93 && f<=97){mc_Play.mc_GamePause.gotoAndStop(f-92);layer("pause"+(f-92),mc_Play,160,120);}
    if(f==98)mc_Play.gotoAndStop(3);
    if(f>=99 && f<=128){mc_Play.mc_GameOver.gotoAndStop(f-98);layer("loss"+(f-98),mc_Play,160,120);}
    if(f==129){gotoAndStop(7);shot("count0");}
    if(f==130){
        for(var i=0;i<4;i++)mc_CFrame["mc_tk"+i].gotoAndStop(3);
        mc_CP2Board._visible=false;shot("count1");
    }
    if(f==131){mc_CP2Board._visible=true;shot("count2");}
    if(f==132){
        mc_CP1Board.txt_P1score.text="0123456789";
        mc_CP1Board.txt_P1pts0.text="012345";
        mc_CP1Board.txt_P1pts1.text="6789";
        mc_CP1Board.txt_P1kill0.text="20";
        mc_CP1Board.txt_P1bonus.text="BONUS! 1000";
        mc_CP2Board.txt_P2bonus.text="BONUS! 1000";
        mc_CP2Board.txt_P2pts0.text="500";
        mc_CP2Board.txt_P2kill0.text="20";
        mc_CFrame.txt_Cnhiscore.text="HI-SCORE    20000";
        mc_CFrame.txt_Cnlevel.text="STAGE  1";
        shot("countnumbers");
    }
    if(f==133)gotoAndStop(8);
    if(f>=134 && f<=193){mc_End.gotoAndStop(f-133);shot("end"+(f-133));}
    if(f==194)gotoAndStop(9);
    if(f==195){mc_OvrHiscore.txt_Ovrhiscore.text="HI-SCORE    012345";shot("hi");}
    if(f==196){mc_OvrHiscore.txt_Ovrhiscore.text="HI-SCORE    678900";shot("hi2");}
    if(f==197)gotoAndStop(10);
    if(f==198)shot("instructions");
    if(f==199)gotoAndStop(7);
    if(f==200){
        mc_CFrame.txt_Cnhiscore.text="0123456789";
        mc_CFrame.txt_Cnlevel.text="STAGE  12";
        mc_CP1Board.txt_P1score.text="20000";
        mc_CP1Board.txt_P1killtotal.text="0";
        mc_CP1Board.txt_P1pts0.text="0";
        mc_CP2Board.txt_P2score.text="20000";
        shot("numbers");
    }
    if(f==201)gotoAndStop(5);
    if(f==202){
        mc_PStartMsg.txt_Stlevel.border=true;
        mc_PStartMsg.txt_Stlevel.background=true;
        mc_PStartMsg.txt_Stlevel.backgroundColor=0;
        mc_PStartMsg.txt_Stlevel.text="STAGE  12";
        shot("stage2");
    }
    if(f==203){mc_PStartMsg.txt_Stlevel.text="STAGE  1";shot("stage1");}
    // Device fonts use subpixel coverage on opaque surfaces. Capture each digit
    // over the brickwork at the original field positions, not on transparency.
    if(f==204)gotoAndStop(6);
    if(f>=205 && f<215){
        var digits="";
        for(var k=0;k<10;k++)digits+=String(f-205);
        mc_PMessage.txt_Level.text=digits.substr(0,2);
        mc_PMessage.txt_ComingEnemy.text=digits.substr(0,2);
        mc_PMessage.txt_LifeP1.text=digits.substr(0,5);
        mc_PMessage.txt_LifeP2.text=digits.substr(0,5);
        mc_PMessage.txt_ScoreP1.text=digits;
        mc_PMessage.txt_ScoreP2.text=digits;
        shot("hud"+(f-205));
    }
    if(f==215)spriteSheet("MsP1",1,34,5);
    if(f==216)spriteSheet("MsP2",1,34,5);
    if(f==217)spriteSheet("Ms_Shell",1,6,5);
    if(f==218)gotoAndStop(7);
    if(f==219){mc_CFrame.txt_Cnlevel.text="0123456789";shot("red");}
    if(f==220)gotoAndStop(3);
    if(f>=221 && f<=269){mc_Logo.gotoAndStop(f-220);shot("logo"+(f-220));}
    if(f>=270 && f<=275)spriteSheet("MsBoom",1,30,f-269);
    if(f==279)send("done",f);
}
