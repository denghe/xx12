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
    v.sendAndLoad("http://127.0.0.1:6766/"+name,new LoadVars(),"POST");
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
