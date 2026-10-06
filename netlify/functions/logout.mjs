import {sessionCookie,sameOrigin} from '../../site/lib/auth.mjs';
export default async function logout(request){
 if(request.method!=='POST')return new Response(null,{status:405,headers:{Allow:'POST'}});
 if(!sameOrigin(request))return new Response(null,{status:403});
 return new Response(null,{status:204,headers:{'Set-Cookie':sessionCookie('',0),'Cache-Control':'no-store'}});
}
