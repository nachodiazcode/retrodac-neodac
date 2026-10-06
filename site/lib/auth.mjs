export const COOKIE='__Host-retrodac';
export const ISSUER='retrodac-neodac';
export const TTL=8*60*60;
const encoder=new TextEncoder();
function encode(bytes){return btoa(String.fromCharCode(...bytes)).replaceAll('+','-').replaceAll('/','_').replace(/=+$/,'');}
function decode(value){if(!/^[A-Za-z0-9_-]+$/.test(value))throw new Error('encoding');return Uint8Array.from(atob(value.replaceAll('-','+').replaceAll('_','/')+'='.repeat((4-value.length%4)%4)),c=>c.charCodeAt(0));}
function segment(value){return encode(encoder.encode(JSON.stringify(value)));}
async function key(secret){if(typeof secret!=='string'||secret.length<64)throw new Error('configuration');return crypto.subtle.importKey('raw',encoder.encode(secret),{name:'HMAC',hash:'SHA-256'},false,['sign','verify']);}
export async function issueToken(subject,secret,now=Math.floor(Date.now()/1000)){
 const data=segment({alg:'HS256',typ:'JWT'})+'.'+segment({sub:subject.normalize('NFC'),iss:ISSUER,aud:ISSUER,iat:now,exp:now+TTL});
 return data+'.'+encode(new Uint8Array(await crypto.subtle.sign('HMAC',await key(secret),encoder.encode(data))));
}
export async function verifyToken(token,secret,subject,now=Math.floor(Date.now()/1000)){
 try{
  if(typeof token!=='string'||token.length>4096)return false;
  const parts=token.split('.');if(parts.length!==3)return false;
  const header=JSON.parse(new TextDecoder().decode(decode(parts[0])));
  if(header.alg!=='HS256'||header.typ!=='JWT')return false;
  if(!await crypto.subtle.verify('HMAC',await key(secret),decode(parts[2]),encoder.encode(parts[0]+'.'+parts[1])))return false;
  const claims=JSON.parse(new TextDecoder().decode(decode(parts[1])));
  return claims.iss===ISSUER&&claims.aud===ISSUER&&claims.sub===subject?.normalize('NFC')&&Number.isInteger(claims.exp)&&Number.isInteger(claims.iat)&&claims.exp>now&&claims.iat<=now+30&&claims.exp-claims.iat===TTL;
 }catch{return false;}
}
export function readCookie(request){const entry=(request.headers.get('cookie')||'').split(';').map(s=>s.trim()).find(s=>s.startsWith(COOKIE+'='));return entry?.slice(COOKIE.length+1);}
export function sessionCookie(token,maxAge=TTL){return `${COOKIE}=${token}; Path=/; HttpOnly; Secure; SameSite=Strict; Max-Age=${maxAge}`;}
export function sameOrigin(request){return request.headers.get('origin')===new URL(request.url).origin;}
