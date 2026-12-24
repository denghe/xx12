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
    v.sendAndLoad("http://127.0.0.1:7239/"+name,new LoadVars(),"POST");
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
