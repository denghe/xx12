Color.prototype.setTint = function(r, g, b, amount)
{
   var _loc4_ = 100 - amount;
   var _loc2_ = new Object();
   _loc2_.ra = _loc2_.ga = _loc2_.ba = _loc4_;
   var _loc3_ = amount / 100;
   _loc2_.rb = r * _loc3_;
   _loc2_.gb = g * _loc3_;
   _loc2_.bb = b * _loc3_;
   this.setTransform(_loc2_);
};
i = 0;
amt = _global.shieldamtORIG;
wait = 50 - amt;
lnum = 6;
mod = wait / lnum;
aspeed = 2;
twrnum = _global.twrshieldnum;
_global.twrshieldnum++;
_global.findshield();
this.onEnterFrame = function()
{
   if(_global.pausing == 0)
   {
      j = 0;
      while(j < lnum)
      {
         if(Math.round(j * mod) == i)
         {
            this["l" + j].A = 40;
         }
         if(this["l" + j].A > 0)
         {
            this["l" + j].A -= aspeed;
            if(_root._currentframe != 5)
            {
               this["l" + j].A = 0;
            }
            c = new Color(this["l" + j]);
            c.setTint(Math.random() * 150,Math.random() * 100 + 150,Math.random() * 200,this["l" + j].A);
         }
         j++;
      }
      i++;
      if(i > wait)
      {
         i = 0;
      }
   }
};
