import {scryptSync,timingSafeEqual} from 'node:crypto';
import {issueToken,sessionCookie,sameOrigin} from '../../site/lib/auth.mjs';
const reply=(status,message,headers={})=>Response.json({message},{status,headers:{'Cache-Control':'no-store',...headers}});
export default async function login(request){
 if(request.method!=='POST')return reply(405,'Método no permitido',{'Allow':'POST'});
 if(!sameOrigin(request))return reply(403,'Origen no permitido');
 const {AUTH_USERNAME,AUTH_PASSWORD_HASH,AUTH_PASSWORD_SALT,JWT_SECRET}=process.env;
 if(!AUTH_USERNAME||!AUTH_PASSWORD_HASH||!AUTH_PASSWORD_SALT||!JWT_SECRET||JWT_SECRET.length<64)return reply(503,'Acceso temporalmente no disponible');
 try{
  const raw=await request.text();if(raw.length>4096)return reply(413,'Solicitud demasiado grande');
  const {username,password}=JSON.parse(raw);
  if(typeof username!=='string'||typeof password!=='string'||username.length>160||password.length>512)return reply(401,'Usuario o contraseña incorrectos');
  const expected=Buffer.from(AUTH_PASSWORD_HASH,'hex'); const actual=scryptSync(password,Buffer.from(AUTH_PASSWORD_SALT,'hex'),64);
  const validPassword=expected.length===actual.length&&timingSafeEqual(actual,expected);
  if(!validPassword||username.normalize('NFC')!==AUTH_USERNAME.normalize('NFC'))return reply(401,'Usuario o contraseña incorrectos');
  const token=await issueToken(AUTH_USERNAME,JWT_SECRET);
  return reply(200,'Acceso correcto',{'Set-Cookie':sessionCookie(token)});
 }catch{return reply(400,'No se pudo procesar el acceso');}
}
export const config={rateLimit:{windowLimit:10,windowSize:60,aggregateBy:['ip']}};
