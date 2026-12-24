function dumpChildren(mc,label){
    var s="";
    for(var i=0;i<10;i++){
        var c=mc["button"+i]; if(c!=undefined) s+=" btn"+i+"("+c._x+","+c._y+")";
    }
    for(var k in mc){
        if(typeof mc[k]=="movieclip") s+=" "+k+"["+mc[k]._x+","+mc[k]._y+",f"+mc[k]._currentframe+"]";
    }
    send(label,s);
}
function probe(){
    var f=gframe;
    if(f==20) shot("load20");
    if(f==60){ shot("load60"); _root.gotoAndStop(3); }
    if(f==70){ shot("menu70"); dumpChildren(_root.mainmenu,"mm"); dumpChildren(_root,"root"); }
    if(f==80){
        // main menu page 2 campaign
        _root.mainmenu.gotoAndStop(2); shot("menu_p2");
    }
    if(f==90){ _root.mainmenu.gotoAndStop(3); shot("menu_p3"); }
    if(f==100){ _root.mainmenu.gotoAndStop(4); shot("menu_p4"); }
    if(f==110){ _root.mainmenu.gotoAndStop(5); shot("menu_p5"); }
    if(f==120){ _root.mainmenu.gotoAndStop(6); shot("menu_p6"); }
    if(f==130){ _root.mainmenu.gotoAndStop(1);
        _root.mainmenu.menudiff._x = 266; _root.mainmenu.menudiff._y = 200; }
    if(f==136){ shot("menu_diff"); send("done",f); }
}
