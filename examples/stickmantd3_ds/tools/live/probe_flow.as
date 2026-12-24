function probe(){
    var f=gframe;
    if(f==20) _root.gotoAndStop(3);
    if(f==35){
        var m=_root.mainmenu; var s="mm f="+m._currentframe;
        for(var d=1;d<20;d++){ var c=m.getInstanceAtDepth(d); if(c!=undefined) s+=" d"+d+"="+c._target+"(f"+c._currentframe+",x"+Math.round(c._x)+",y"+Math.round(c._y)+",w"+Math.round(c._width)+",h"+Math.round(c._height)+")"; }
        send("mmtree",s);
    }
    if(f==40){ var c=_root.mainmenu.getInstanceAtDepth(2); send("btn1383","type="+typeof(c)+" f="+c._currentframe); try{c.onRelease();}catch(e){send("err",""+e);} }
    if(f==48){ shot("after_play"); var m=_root.mainmenu; send("after", "mm f="+m._currentframe+" rootf="+_root._currentframe); }
    if(f==58){ var c=_root.mainmenu.getInstanceAtDepth(2); try{c.gotoAndStop("play");}catch(e){send("err2",""+e);} }
    if(f==66){ shot("after_label"); send("done",f); }
}
