LC = new LocalConnection();
var domain = LC.domain();
if(domain != "kongregate.com" and domain != "chat.kongregate.com")
{
   _global.KONG = false;
}
else
{
   _global.KONG = true;
}
