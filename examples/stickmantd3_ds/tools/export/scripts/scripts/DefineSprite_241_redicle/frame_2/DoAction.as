Mouse.hide();
this.sized = 0;
Trot = 0;
m = 0.5;
stop();
this.onEnterFrame = function()
{
   if(this.sized > 0)
   {
      this.sized *= 0.92;
      this.sized -= 3;
      if(sized < 0)
      {
         sized = 0;
      }
   }
   this.saw._rotation += (Trot - this.saw._rotation) * m;
   if(Trot < -10)
   {
      this._x = _root._xmouse + Math.random() * 6 - 3;
      this._y = _root._ymouse + Math.random() * 6 - 3;
   }
   else if(_global.pausing == 0)
   {
      this._x = _root._xmouse;
      this._y = _root._ymouse;
   }
};
