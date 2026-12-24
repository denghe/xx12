function probe(){
    var f=gframe;
    if(f==60){
        _root.logo.gotoAndPlay(2);
        _root.gotoAndStop(2);
        _root.playbtn.play();
    }
    if(f>=61 && (f%4)==1){
        var s="rootf="+_root._currentframe+" housef="+(_root.house!=undefined?_root.house._currentframe:-1)+" logof="+(_root.logo!=undefined?_root.logo._currentframe:-1);
        if(_root.house!=undefined){
            for(var k in _root.house){
                var c=_root.house[k];
                if(typeof c=="movieclip"){
                    s+=" | child "+k+" fr="+c._currentframe+"/"+c._totalframes+" x="+Math.round(c._x)+" y="+Math.round(c._y)+" sx="+Math.round(c._xscale)+" a="+Math.round(c._alpha);
                }
            }
        }
        send("t"+f, s);
    }
    if(f==230){ send("done",f); }
}