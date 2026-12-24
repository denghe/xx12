function probe(){
    var f=gframe;
    if(f==20) _root.gotoAndStop(3);
    if(f==35) _root.gotoAndStop(6);
    if(f==45){
        _root.onEnterFrame=null;
        var b=_root.buyscreen;
        var bs=b.button2;
        bs.swapDepths(b.getNextHighestDepth());
        bs._xscale=200; bs._yscale=200;
        b.infobox.title.gotoAndStop("uzi");
        b.infobox.gunicon.gotoAndStop("uzi");
        b.infobox.cost="$800";
        b.infobox.info.gotoAndStop("uzi");
        b.infobox.upgrades.gotoAndStop(2);
        b.infobox.buybutton.gotoAndStop(1);
    }
    if(f==58){ shot("hover_uzi"); _root.buyscreen.button2._xscale=160; _root.buyscreen.button2._yscale=160; }
    if(f==70){ shot("press_uzi"); }
    if(f==82){
        var b=_root.buyscreen;
        b.button2._xscale=100; b.button2._yscale=100;
        var p=b.button1; p.swapDepths(b.getNextHighestDepth()); p._xscale=160; p._yscale=160;
        b.infobox.title.gotoAndStop("pistol");
        b.infobox.gunicon.gotoAndStop("pistol");
        b.infobox.cost=""; b.infobox.info.gotoAndStop("blank"); b.infobox.buybutton.gotoAndStop(2); b.infobox.upgrades.gotoAndStop(1);
        _global.upgradecheck("pistol","gun");
        shot("press_pistol");
    }
    if(f==94){ var p=_root.buyscreen.button1; p._xscale=200; p._yscale=200; shot("hover_pistol"); }
    if(f==104){ send("done","x"); }
}
