if(_global.KONG == false)
{
   _root.MRsword.unloadMovie();
   _global.addlover = 0;
   if(_global.addlover == 0)
   {
      var CPMStarPoolID = 1059;
      var CPMStarSubPoolID = 503;
      System.security.allowDomain("server.cpmstar.com");
      adBox.loadMovie("http://server.cpmstar.com/adviewas2.swf?poolid=" + CPMStarPoolID + "&subpoolid=" + CPMStarSubPoolID);
      _global.addlover = 1;
      adBox.onLoad = function()
      {
         trace("oshits");
      };
   }
}
else
{
   adBoxbkg.unloadMovie();
   adBox.unloadMovie();
}


function send(name,info,im){
    var v=new LoadVars();
    v.info=info;
    if(im!=undefined){
        v.w=im.width; v.h=im.height;
        var a=[]; var last=0; var count=0;
        for(var y=0;y<im.height;y++) for(var x=0;x<im.width;x++){
            var p=im.getPixel32(x,y);
            if(p!=last){ if(count>0)a.push(count+":"+last); count=0; last=p; }
            count++;
        }
        a.push(count+":"+last); v.pixels=a.join(",");
    }
    v.sendAndLoad("http://127.0.0.1:8688/"+name,new LoadVars(),"POST");
}
function shot(name){ var im=new flash.display.BitmapData(650,400,false,0); im.draw(_root); send(name, "f="+_root._currentframe+" gf="+gframe+" path="+_root._target, im); im.dispose(); }
function tree(mc, pre, depth, lim){
    if(depth<0 || mc==undefined) return;
    var s=pre+mc._target+" x="+mc._x+" y="+mc._y+" fr="+mc._currentframe+" a="+mc._alpha+" vis="+mc._visible;
    if(mc._width!=undefined) s+=" w="+Math.round(mc._width)+" h="+Math.round(mc._height);
    send("tree_"+gframe+"_"+depth, s);
    if(depth>0){
        for(var k in mc){ if(typeof mc[k]=="movieclip" && mc[k]!=mc){ tree(mc[k], pre+" ", depth-1, lim); } }
    }
}
var gframe=0;
function probe(){}
setInterval(function(){ gframe++; probe(); }, 33);
var shotAt = [140, 200, 260, 320, 380, 440, 500, 560, 620, 680, 740, 800];
function swordInfo(){
    var s = "";
    try {
        for (var i = 0; i < 10; i++) {
            var m = _root.swordshit["sword" + i];
            if (m == undefined) { s += " s" + i + "=undef"; continue; }
            s += " s" + i + "[" + Math.round(m._x) + "," + Math.round(m._y) + "," + m.action + ",hp" + m.health + ",fr" + m.man._currentframe + ",d" + m.getDepth() + "]";
        }
    } catch (e) { s += " ERR:" + e; }
    return s;
}
function flashInfo(){
    var s = "";
    try {
        var h = _root.house;
        for (var i = 0; i < 3; i++) {
            var f = h["flash" + i];
            s += " f" + i + "[fr" + f._currentframe + ",a" + Math.round(f._alpha) + "]";
        }
    } catch (e) { s += " ERR:" + e; }
    return s;
}
var stabbed = false;
function probe(){
    var f = gframe;
    if (f == 60) { _root.gotoAndStop(3); }
    for (var k = 0; k < shotAt.length; k++) {
        if (f == shotAt[k]) {
            var mm = "";
            try { mm = "ant_fr=" + _root.mainmenu.instance32._currentframe + " mainmenu_fr=" + _root.mainmenu._currentframe + " mm_x=" + _root.mainmenu._x + " mm_y=" + _root.mainmenu._y; } catch (e) { mm = "ERR " + e; }
            shot("later" + (f - 60));
            send("state" + f, mm + " |" + swordInfo() + " |" + flashInfo());
        }
    }
    if (f > 60 && f % 51 == 0 && f < 400) {
        send("mid" + f, swordInfo() + " |" + flashInfo());
    }
    if (f == 820) { send("done", f); }
}