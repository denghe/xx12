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
    v.sendAndLoad("http://127.0.0.1:9608/"+name,new LoadVars(),"POST");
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
