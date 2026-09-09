import {getCountries, getCountryCallingCode, parsePhoneNumberFromString, type CountryCode} from "libphonenumber-js/min";

const names = new Intl.DisplayNames(["zh-Hans"], {type:"region"});
const preferred: CountryCode[] = ["CN", "SG", "HK", "MO", "TW"];
export const phoneRegions = getCountries().map(country => ({country, code:getCountryCallingCode(country), name:names.of(country) ?? country}))
  .sort((a,b) => {
    const ai=preferred.indexOf(a.country), bi=preferred.indexOf(b.country);
    return (ai<0?999:ai)-(bi<0?999:bi) || a.name.localeCompare(b.name,"zh-Hans");
  });

// The saved, displayed number remains the sole source for linked QR codes.
// Opening a legacy number never adds a country or rewrites its text.
export function splitPhone(text: string): {country:CountryCode | ""; local:string} {
  if(text.trim().startsWith("+")) {
    const phone=parsePhoneNumberFromString(text,{extract:false});
    if(phone?.country && !phone.ext) return {country:phone.country, local:phone.nationalNumber};
  }
  return {country:"",local:text};
}
export function composePhone(country:CountryCode | "", local:string):string {
  if(!country)return local;
  const value=local.trim();
  if(!value || !/^[+0-9\s()-]+$/.test(value)) throw Error("请输入完整手机号，可包含空格、括号或短横线");
  const phone=parsePhoneNumberFromString(value,{defaultCountry:country,extract:false});
  if(!phone || !phone.isPossible() || phone.ext) throw Error("请检查所选国家／地区及号码长度");
  if(phone.countryCallingCode!==getCountryCallingCode(country)) throw Error("号码已有其他区号，请选择对应国家／地区");
  return `+${phone.countryCallingCode} ${phone.nationalNumber}`;
}
