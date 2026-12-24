wide = 600;
high = 200;
Xpixelinc = wide / (_global.day + 1);
Ypixelinc = 5;
Ybarinc = 50;
daytextinc = 1;
tempmoneydollar = true;
earnedmoneydollar = true;
_root.daynum = "DAY " + _global.day;
if(_global.day > 5)
{
   daytextinc = 5;
}
if(_global.day > 30)
{
   daytextinc = 10;
}
if(_global.day > 100)
{
   daytextinc = 20;
}
i = 1;
while(i < _global.day + 1)
{
   G[i + "earnedmoney"] = random(100) + 100;
   i++;
}
createEmptyMovieClip("lines",graph.getDepth() - 999);
lines._y = graph._y;
lines._x = graph._x;
i = 0;
while(i < _global.day / daytextinc + 1)
{
   if(i == 0)
   {
      lines.attachMovie("daytext","daytext" + i,lines.getNextHighestDepth());
      lines["daytext" + i]._y = 20;
      lines["daytext" + i]._x = Xpixelinc;
      lines["daytext" + i].text = "DAY 1";
   }
   else
   {
      lines.attachMovie("daytext","daytext" + i,lines.getNextHighestDepth());
      lines["daytext" + i]._y = 20;
      lines["daytext" + i]._x = i * Xpixelinc * daytextinc;
      lines["daytext" + i].text = "DAY " + i * daytextinc;
   }
   j = 1;
   while(j < _global.day + 1)
   {
      if(Math.round(j / 5) == j / 5)
      {
         lines.lineStyle(4,0,100);
      }
      else
      {
         lines.lineStyle(2,12303291,100);
      }
      lines.moveTo(j * Xpixelinc,3);
      lines.lineTo(j * Xpixelinc,10);
      j++;
   }
   i++;
}
_root.drawgrid = function()
{
   graph.lineStyle(1,15395562,100);
   j = 1;
   while(j <= _global.day)
   {
      graph.moveTo(j * Xpixelinc,0);
      graph.lineTo(j * Xpixelinc,- high);
      j++;
   }
   j = 1;
   while(j < high)
   {
      k = Math.round(j / Ypixelinc);
      if(Math.round(k / Ybarinc) == k / Ybarinc)
      {
         graph.moveTo(0,- j);
         graph.lineTo(wide,- j);
         graph.attachMovie("ybarnum","ybarnum" + j,graph.getNextHighestDepth());
         graph["ybarnum" + j]._x = 0;
         graph["ybarnum" + j]._y = - j;
         graph["ybarnum" + j].number = k;
      }
      j++;
   }
};
_root.drawstat = function(stat1, money)
{
   j = 0;
   while(j < high)
   {
      graph["ybarnum" + j].removeMovieClip();
      j++;
   }
   graph.clear();
   _root.stat = stat1;
   _root[stat1].selected = true;
   highest = 0;
   l = 1;
   while(l < _global.day + 1)
   {
      if(G[l + stat1] > highest)
      {
         highest = G[l + stat1];
      }
      l++;
   }
   if(highest < 10)
   {
      highest = 10;
      Ypixelinc = 100;
   }
   else
   {
      Ypixelinc = high * 0.75 / highest;
   }
   trace(highest);
   drawgrid();
   graph.lineStyle(2,35071,100);
   graph.moveTo(0,0);
   l = 1;
   while(l < _global.day + 1)
   {
      graph.lineTo(l * Xpixelinc,(- Ypixelinc) * G[l + stat1]);
      G[l + "X"] = l * Xpixelinc;
      G[l + "Y"] = G[l + stat1] * Ypixelinc;
      l++;
   }
   youdead._x = G[_global.day + "X"] + graph._x;
   youdead._y = - G[_global.day + "Y"] + 10 + graph._y;
};
drawstat("earnedmoney");
this.onEnterFrame = function()
{
   numbar._y = 10000;
   i = 1;
   while(i <= _global.day)
   {
      if(Math.abs(graph._xmouse - G[i + "X"]) < 15 and Math.abs(- graph._ymouse - G[i + "Y"]) < 15)
      {
         if(_root[stat + "dollar"])
         {
            numbar.text = "$" + G[i + stat];
         }
         else
         {
            numbar.text = G[i + stat];
         }
         numbar._x = _xmouse;
         numbar._y = _ymouse;
      }
      i++;
   }
};
