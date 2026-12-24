var holenum = 0;
var size = 5;
this.shoot = function(X, Y)
{
   this.draw.attachMovie("pausebullethole","hole" + holenum,holenum + 1);
   this.draw["hole" + holenum]._x = X;
   this.draw["hole" + holenum]._y = Y;
   this.draw.createEmptyMovieClip("draw" + holenum,holenum - 9999);
   this.draw["draw" + holenum]._x = X;
   this.draw["draw" + holenum]._y = Y;
   this.draw["draw" + holenum].lineStyle(1,0,0);
   var _loc6_ = "linear";
   var _loc5_ = [0,16777215];
   var _loc4_ = [20,70];
   var _loc8_ = [0,255];
   var _loc3_ = new flash.geom.Matrix();
   _loc3_.createGradientBox(20,20,45,-10,-10);
   var _loc7_ = "pad";
   this.draw["draw" + holenum].beginGradientFill(_loc6_,_loc5_,_loc4_,_loc8_,_loc3_,_loc7_);
   this.draw["draw" + holenum].moveTo(-10,-10);
   inc = 0.4186666666666667;
   dist = Math.random() * (size / 2) + size;
   this.draw["draw" + holenum].moveTo(0 * dist,1 * dist);
   i = inc;
   while(i < 6.28)
   {
      dist = Math.random() * size + size;
      this.draw["draw" + holenum].lineTo(Math.sin(i) * dist,Math.cos(i) * dist);
      i += inc;
   }
   _root.pistol.start();
   holenum++;
};
this.onMouseDown = function()
{
   this.shoot(_root._xmouse,_root._ymouse);
};
