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
