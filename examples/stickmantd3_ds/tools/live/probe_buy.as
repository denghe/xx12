function probe(){
    var f=gframe;
    if(f==20) _root.gotoAndStop(3);
    if(f==35) _root.gotoAndStop(6);
    if(f==45){ shot("buy45"); }
    if(f==55){
        var b=_root.buyscreen;
        var s="bs x="+b._x+" y="+b._y+" w="+b._width+" h="+b._height+" gunset="+_global.gunset+" money="+_global.money+" day="+_global.day;
        for(var i=1;i<=14;i++){ var c=b["button"+i]; if(c) s+=" b"+i+"("+c._x+","+c._y+","+c._width+","+c._height+")"; }
        send("buyinfo",s);
        shot("buy55");
    }
    if(f==65){
        // call weapon set and towerset to see both tabs
        _global.towerset(); shot("buy_towers");
    }
    if(f==75){ _root.gotoAndStop(5); }
    if(f==90){ shot("fight90"); _root.gotoAndStop(4); }
    if(f==100){ shot("fade100"); send("done",f); }
}
