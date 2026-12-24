this.resett = function()
{
   this._x = -20;
   this._y = random(45) - 49;
   speed = Math.random() * 5 + 15;
   this._alpha = random(100);
};
this.resett();
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      this._x -= speed;
      this._alpha -= 15;
      if(this._x < -100)
      {
         this.resett();
      }
   }
   else
   {
      this._alpha = 0;
   }
};
