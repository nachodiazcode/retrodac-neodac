import {readCookie,verifyToken} from '../../site/lib/auth.mjs';
export default async function gate(request,context){
 const secret=Netlify.env.get('JWT_SECRET'),username=Netlify.env.get('AUTH_USERNAME');
 if(!secret||!username)return new Response('Acceso temporalmente no disponible',{status:503,headers:{'Cache-Control':'no-store'}});
 const valid=await verifyToken(readCookie(request),secret,username);
 if(!valid)return new Response(null,{status:302,headers:{Location:'/login.html','Cache-Control':'no-store','Vary':'Cookie'}});
 const response=await context.next();response.headers.set('Cache-Control','private, no-store');response.headers.set('Vary','Cookie');return response;
}
export const config={path:'/*',excludedPath:['/login.html','/assets/*','/favicon.ico','/.netlify/functions/login','/.netlify/functions/logout']};
