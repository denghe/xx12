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
    v.sendAndLoad("http://127.0.0.1:6307/"+name,new LoadVars(),"POST");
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
function probe(){
    var f=gframe;
    if(f==20) _root.gotoAndStop(3);
    if(f==40){
        _global.gametype=1; _global.gametypelabel="campaign";
        _global.day=6; _global.money=1400; _global.health=100; _global.maxhealth=100; _global.walllvl=1;
        _global.setguys();
        _root.swordshit.unloadMovie();
        _root.gotoAndStop(4);
    }
    if(f==120) shot("live_fight_120");
    if(f==170) shot("live_fight_170");
    if(f==220) shot("live_fight_220");
    if(f==228) send("done",f);
}
